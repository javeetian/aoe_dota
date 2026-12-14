#include "Graybox/EmpireGrayboxPiece.h"

#include "Animation/AnimSequence.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Graybox/EmpireGrayboxVisuals.h"
#include "Graybox/GrayboxMap.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr float ImpactDuration = 0.26f;
constexpr float AttackDuration = 0.28f;

bool IsUnit(EEmpirePieceKind Kind)
{
    return Kind == EEmpirePieceKind::FriendlyUnit || Kind == EEmpirePieceKind::EnemyUnit;
}

bool IsRanged(const FEmpirePieceState& State)
{
    return State.Unit == EEmpireUnitType::Archer || State.EnemyRole == EEmpireEnemyRole::Archer;
}

EEmpireResourceKind DisplayedCargo(const FEmpirePieceState& State)
{
    return State.CarriedAmount > 0 ? State.CarriedResource : EEmpireResourceKind::None;
}

bool HasStyleChanged(const FEmpirePieceState& Before, const FEmpirePieceState& After)
{
    return Before.Kind != After.Kind || Before.Unit != After.Unit || Before.EnemyRole != After.EnemyRole ||
        Before.Nation != After.Nation ||
        (After.Kind == EEmpirePieceKind::Facility &&
            (Before.Facility != After.Facility || Before.bConstructing != After.bConstructing)) ||
        (After.Kind == EEmpirePieceKind::Resource &&
            (Before.Resource != After.Resource || (Before.ResourceLeft > 0) != (After.ResourceLeft > 0))) ||
        (After.Unit == EEmpireUnitType::Farmer && DisplayedCargo(Before) != DisplayedCargo(After));
}
}

AEmpireGrayboxPiece::AEmpireGrayboxPiece()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    SetReplicateMovement(true);
    SetNetUpdateFrequency(20.0f);

    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.bAllowTickOnDedicatedServer = false;
    PrimaryActorTick.TickInterval = 1.0f / 30.0f;

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shape"));
    Mesh->SetupAttachment(GetRootComponent());
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
    Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);

    VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualBody"));
    VisualRoot->SetupAttachment(GetRootComponent());
    LeftStride = CreateDefaultSubobject<USceneComponent>(TEXT("LeftStride"));
    LeftStride->SetupAttachment(VisualRoot.Get());
    RightStride = CreateDefaultSubobject<USceneComponent>(TEXT("RightStride"));
    RightStride->SetupAttachment(VisualRoot.Get());

    // Keep hard CDO references to the runtime primitives/material used by the local kits.
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereAsset(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeAsset(TEXT("/Engine/BasicShapes/Cone.Cone"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialAsset(
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Cube = CubeAsset.Object;
    Sphere = SphereAsset.Object;
    Cylinder = CylinderAsset.Object;
    Cone = ConeAsset.Object;
    BaseMaterial = MaterialAsset.Object;
}

void AEmpireGrayboxPiece::BeginPlay()
{
    Super::BeginPlay();
    LastVisualLocation = GetActorLocation();
    RefreshVisualTick();
}

void AEmpireGrayboxPiece::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AEmpireGrayboxPiece, Piece);
}

FVector AEmpireGrayboxPiece::GetLabelLocation() const
{
    const double QueryTop = Mesh->GetRelativeLocation().Z * 2.0;
    return GetActorLocation() + FVector(0, 0, FMath::Max(QueryTop, VisualHeight) + 14.0);
}

void AEmpireGrayboxPiece::SetPiece(const FEmpirePieceState& State)
{
    if (HasAuthority())
    {
        Piece = State;
        ApplyAppearance();
        ForceNetUpdate();
    }
}

void AEmpireGrayboxPiece::ApplyAppearance()
{
    const bool bRestyle = HasStyleChanged(Presented, Piece);
    const bool bNewBody = Presented.Kind != Piece.Kind || Presented.Unit != Piece.Unit ||
        (Presented.RuleId != 0 && Presented.RuleId != Piece.RuleId);
    const bool bHit = !bNewBody && Piece.MaxHealth > 0 && Piece.Health < Presented.Health;
    Presented = Piece;

    if (!FApp::CanEverRender() || IsNetMode(NM_DedicatedServer))
    {
        if (bRestyle)
        {
            ApplySelectionShape(false);
        }
        return;
    }

    if (bNewBody)
    {
        LastVisualLocation = GetActorLocation();
        TravelYaw = VisualYaw = StridePhase = StrideHold = StrideWeight = HitTime = AttackTime = 0.0f;
        VisualRoot->SetRelativeTransform(FTransform::Identity);
        LeftStride->SetRelativeLocation(FVector::ZeroVector);
        RightStride->SetRelativeLocation(FVector::ZeroVector);
        if (ImpactCue) { ImpactCue->SetHiddenInGame(true); }
        if (AttackCue) { AttackCue->SetHiddenInGame(true); }
    }
    if (bRestyle)
    {
        RebuildVisuals();
        ApplySelectionShape(!bHasVisuals);
    }
    if (bHasVisuals && bHit)
    {
        StartImpactCue();
    }
    RefreshVisualTick();
}

void AEmpireGrayboxPiece::ApplySelectionShape(bool bShowGraybox)
{
    // The mesh, shape dimensions, and relative position are the legacy visibility trace volume.
    // Hiding it from rendering does not disable query collision.
    Mesh->SetHiddenInGame(!bShowGraybox);
    FVector Scale(0.65, 0.65, 0.65);
    FLinearColor Color(0.11f, 0.48f, 0.85f);
    UStaticMesh* Shape = Cube;
    switch (Piece.Kind)
    {
    case EEmpirePieceKind::Plot:
        Scale = FVector(1.47, 1.47, 0.08);
        Color = FLinearColor(0.48f, 0.52f, 0.48f);
        break;
    case EEmpirePieceKind::FriendlyBase:
        Scale = FVector(1.55, 1.55, 1.35);
        Color = FLinearColor(0.09f, 0.36f, 0.88f);
        break;
    case EEmpirePieceKind::EnemyBase:
        Scale = FVector(1.57, 1.57, 1.8);
        Color = FLinearColor(0.73f, 0.11f, 0.10f);
        break;
    case EEmpirePieceKind::Outpost:
        Scale = FVector(1.05, 1.05, 1.8);
        Color = FLinearColor(0.52f, 0.16f, 0.10f);
        Shape = Cylinder;
        break;
    case EEmpirePieceKind::Facility:
        Scale = FVector(1.45, 1.45, Piece.bConstructing ? 0.38 : 0.92);
        Color = Piece.bConstructing ? FLinearColor(0.83f, 0.51f, 0.16f) :
            FLinearColor(0.20f, 0.48f, 0.77f);
        break;
    case EEmpirePieceKind::Resource:
        Scale = FVector(1.0, 1.0, 0.9);
        Shape = Sphere;
        Color = Piece.Resource == EEmpireResourceKind::Wood ? FLinearColor(0.10f, 0.44f, 0.16f) :
            Piece.Resource == EEmpireResourceKind::Food ? FLinearColor(0.59f, 0.14f, 0.28f) :
            FLinearColor(0.94f, 0.68f, 0.13f);
        if (Piece.ResourceLeft <= 0)
        {
            Scale.Z = 0.18;
            Color = FLinearColor(0.27f, 0.27f, 0.25f);
        }
        break;
    case EEmpirePieceKind::FriendlyUnit:
        if (Piece.Unit == EEmpireUnitType::Farmer)
        {
            Shape = Sphere;
            Color = FLinearColor(0.34f, 0.92f, 0.92f);
        }
        else if (Piece.Unit == EEmpireUnitType::Knight || Piece.Unit == EEmpireUnitType::Ram)
        {
            Scale = FVector(0.93, 0.66, 0.74);
        }
        else if (Piece.Unit == EEmpireUnitType::Guard)
        {
            Shape = Cylinder;
            Scale = FVector(0.69, 0.69, 1.05);
            Color = FLinearColor(0.15f, 0.60f, 0.62f);
        }
        break;
    case EEmpirePieceKind::EnemyUnit:
        if (Piece.EnemyRole == EEmpireEnemyRole::Cavalry)
        {
            Scale = FVector(1.05, 0.66, 0.77);
            Color = FLinearColor(0.84f, 0.11f, 0.20f);
        }
        else if (Piece.EnemyRole == EEmpireEnemyRole::Archer)
        {
            Shape = Cylinder;
            Scale = FVector(0.49, 0.49, 0.91);
            Color = FLinearColor(0.90f, 0.40f, 0.17f);
        }
        else
        {
            Shape = Sphere;
            Color = FLinearColor(0.87f, 0.25f, 0.18f);
        }
        break;
    default:
        Mesh->SetStaticMesh(nullptr);
        return;
    }

    Mesh->SetStaticMesh(Shape);
    Mesh->SetRelativeScale3D(Scale);
    Mesh->SetRelativeLocation(FVector(0, 0, 50.0 * Scale.Z));
    if (!bShowGraybox)
    {
        return;
    }
    if (!GrayboxTint && BaseMaterial)
    {
        GrayboxTint = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        Mesh->SetMaterial(0, GrayboxTint.Get());
    }
    if (GrayboxTint)
    {
        GrayboxTint->SetVectorParameterValue(TEXT("Color"), Color);
    }
}

UStaticMeshComponent* AEmpireGrayboxPiece::NewVisualPart(USceneComponent& Parent)
{
    auto* Part = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
    Part->SetupAttachment(&Parent);
    EmpireGrayboxVisuals::ConfigureVisualMesh(*Part);
    Part->SetHiddenInGame(true);
    AddInstanceComponent(Part);
    Part->RegisterComponent();
    return Part;
}

void AEmpireGrayboxPiece::RebuildVisuals()
{
    using namespace EmpireGrayboxVisuals;
    VisualHeight = 0.0;
    int32 Used = 0;
    bUsesSkeletal = false;
    bUsesMounted = false;
    bPlayingWalk = false;
    bAttackAnimLatched = false;
    IdleAnim = WalkAnim = AttackAnim = nullptr;
    HorseIdleAnim = HorseWalkAnim = HorseGallopAnim = nullptr;
    RiderIdleAnim = RiderWalkAnim = RiderAttackAnim = nullptr;
    if (SkelVisual)
    {
        SkelVisual->SetHiddenInGame(true);
        SkelVisual->SetSkeletalMesh(nullptr);
        SkelVisual->Stop();
    }
    if (RiderSkelVisual)
    {
        RiderSkelVisual->SetHiddenInGame(true);
        RiderSkelVisual->SetSkeletalMesh(nullptr);
        RiderSkelVisual->Stop();
    }

    if (USkeletalMesh* AuthoredSkel = LoadAuthoredUnitSkeletalMesh(Piece))
    {
        if (!SkelVisual)
        {
            SkelVisual = NewObject<USkeletalMeshComponent>(this, NAME_None, RF_Transient);
            SkelVisual->SetupAttachment(VisualRoot.Get());
            SkelVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            SkelVisual->SetGenerateOverlapEvents(false);
            SkelVisual->SetCanEverAffectNavigation(false);
            SkelVisual->SetCastShadow(true);
            AddInstanceComponent(SkelVisual);
            SkelVisual->RegisterComponent();
        }
        SkelVisual->AttachToComponent(VisualRoot.Get(), FAttachmentTransformRules::KeepRelativeTransform);
        SkelVisual->SetSkeletalMesh(AuthoredSkel);
        SkelVisual->SetRelativeTransform(FTransform::Identity);
        SkelVisual->SetHiddenInGame(false);

        const bool bMounted = IsMountedUnit(Piece);
        bUsesMounted = false;
        if (bMounted)
        {
            // LoadAuthoredUnitSkeletalMesh already returned the horse when present.
            const FString NationFolder = Piece.Nation != EEmpireNation::None
                ? EmpireGraybox::NationContentFolder(Piece.Nation)
                : FString(TEXT("France"));
            const FString RiderStem = FString::Printf(TEXT("SK_%s_knight_rider"), *NationFolder.ToLower());
            if (USkeletalMesh* RiderMesh = LoadAuthoredUnitSkeletalMeshNamed(Piece, *RiderStem))
            {
                if (!RiderSkelVisual)
                {
                    RiderSkelVisual = NewObject<USkeletalMeshComponent>(this, NAME_None, RF_Transient);
                    RiderSkelVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    RiderSkelVisual->SetGenerateOverlapEvents(false);
                    RiderSkelVisual->SetCanEverAffectNavigation(false);
                    RiderSkelVisual->SetCastShadow(true);
                    AddInstanceComponent(RiderSkelVisual);
                    RiderSkelVisual->RegisterComponent();
                }
                const FName SaddleSocket(TEXT("socket_saddle"));
                if (SkelVisual->DoesSocketExist(SaddleSocket))
                {
                    RiderSkelVisual->AttachToComponent(
                        SkelVisual.Get(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, SaddleSocket);
                }
                else
                {
                    RiderSkelVisual->AttachToComponent(
                        SkelVisual.Get(), FAttachmentTransformRules::KeepRelativeTransform);
                    RiderSkelVisual->SetRelativeLocation(FVector(18.0f, 0.0f, 95.0f));
                }
                RiderSkelVisual->SetSkeletalMesh(RiderMesh);
                RiderSkelVisual->SetHiddenInGame(false);
                HorseIdleAnim = LoadAuthoredUnitAnimInFolder(Piece, TEXT("Horse"), TEXT("AS_Idle"));
                HorseWalkAnim = LoadAuthoredUnitAnimInFolder(Piece, TEXT("Horse"), TEXT("AS_Walk"));
                HorseGallopAnim = LoadAuthoredUnitAnimInFolder(Piece, TEXT("Horse"), TEXT("AS_Gallop"));
                RiderIdleAnim = LoadAuthoredUnitAnimInFolder(Piece, TEXT("Rider"), TEXT("AS_Idle"));
                RiderWalkAnim = LoadAuthoredUnitAnimInFolder(Piece, TEXT("Rider"), TEXT("AS_Walk"));
                RiderAttackAnim = LoadAuthoredUnitAnimInFolder(Piece, TEXT("Rider"), TEXT("AS_Attack"));
                IdleAnim = HorseIdleAnim;
                WalkAnim = HorseWalkAnim ? HorseWalkAnim : HorseGallopAnim;
                AttackAnim = RiderAttackAnim;
                if (IdleAnim)
                {
                    SkelVisual->PlayAnimation(IdleAnim, true);
                }
                if (RiderIdleAnim && RiderSkelVisual)
                {
                    RiderSkelVisual->PlayAnimation(RiderIdleAnim, true);
                }
                bUsesMounted = true;
            }
        }

        if (!bUsesMounted)
        {
            IdleAnim = LoadAuthoredUnitAnim(Piece, TEXT("AS_Idle"));
            WalkAnim = LoadAuthoredUnitAnim(Piece, TEXT("AS_Walk"));
            AttackAnim = LoadAuthoredUnitAnim(Piece, TEXT("AS_Attack"));
            if (IdleAnim)
            {
                SkelVisual->PlayAnimation(IdleAnim, true);
            }
        }

        VisualHeight = AuthoredSkel->GetBounds().BoxExtent.Z * 2.0;
        bUsesSkeletal = true;
        bHasVisuals = true;
        for (UStaticMeshComponent* Part : VisualParts)
        {
            if (Part)
            {
                Part->SetHiddenInGame(true);
            }
        }
        return;
    }

    if (UStaticMesh* Authored = LoadAuthoredUnitMesh(Piece))
    {
        if (Used == VisualParts.Num())
        {
            VisualParts.Add(NewVisualPart(*VisualRoot.Get()));
        }
        UStaticMeshComponent* Model = VisualParts[Used++].Get();
        if (Model->GetAttachParent() != VisualRoot.Get())
        {
            Model->AttachToComponent(VisualRoot.Get(), FAttachmentTransformRules::KeepRelativeTransform);
        }
        Model->SetStaticMesh(Authored);
        Model->OverrideMaterials.Reset();
        Model->SetRelativeTransform(FTransform::Identity);
        Model->SetCastShadow(true);
        Model->SetHiddenInGame(false);
        VisualHeight = Authored->GetBoundingBox().Max.Z;
        bHasVisuals = true;
        for (int32 Index = Used; Index < VisualParts.Num(); ++Index)
        {
            VisualParts[Index]->SetHiddenInGame(true);
        }
        return;
    }
    if (Cube && Sphere && Cylinder && Cone && BaseMaterial)
    {
        const FKit Kit = MakeKit(Piece);
        for (const FPart& Part : Kit)
        {
            USceneComponent* Parent = VisualRoot.Get();
            switch (Part.Layer)
            {
            case ELayer::Ground: Parent = GetRootComponent(); break;
            case ELayer::LeftStride: Parent = LeftStride.Get(); break;
            case ELayer::RightStride: Parent = RightStride.Get(); break;
            default: break;
            }
            if (Used == VisualParts.Num())
            {
                VisualParts.Add(NewVisualPart(*Parent));
            }
            UStaticMeshComponent* Model = VisualParts[Used++].Get();
            if (Model->GetAttachParent() != Parent)
            {
                Model->AttachToComponent(Parent, FAttachmentTransformRules::KeepRelativeTransform);
            }
            UStaticMesh* Shape = Cube.Get();
            switch (Part.Shape)
            {
            case EShape::Sphere: Shape = Sphere.Get(); break;
            case EShape::Cylinder: Shape = Cylinder.Get(); break;
            case EShape::Cone: Shape = Cone.Get(); break;
            default: break;
            }
            Model->SetStaticMesh(Shape);
            Model->SetMaterial(0, GetPaletteTint(*BaseMaterial, Part.Color));
            Model->SetRelativeTransform(Part.Transform);
            Model->SetCastShadow(Part.Layer != ELayer::Ground && Part.Transform.GetScale3D().GetMin() >= 0.05);
            Model->SetHiddenInGame(false);
            VisualHeight = FMath::Max(VisualHeight, Shape->GetBounds().GetBox().TransformBy(Part.Transform).Max.Z);
        }
    }
    bHasVisuals = Used > 0;
    // Reuse the kit slots when a plot is built/reclaimed or a farmer changes cargo.
    for (int32 Index = Used; Index < VisualParts.Num(); ++Index)
    {
        VisualParts[Index]->SetHiddenInGame(true);
    }
}

void AEmpireGrayboxPiece::RefreshVisualTick()
{
    SetActorTickEnabled(bHasVisuals && ((IsUnit(Piece.Kind) && Piece.Health > 0) || HitTime > 0 || AttackTime > 0));
}

void AEmpireGrayboxPiece::StartImpactCue()
{
    if (!ImpactCue)
    {
        ImpactCue = NewVisualPart(*GetRootComponent());
        ImpactCue->SetStaticMesh(Cube.Get());
        ImpactCue->SetMaterial(0, EmpireGrayboxVisuals::GetPaletteTint(*BaseMaterial, {255, 215, 99}));
        ImpactCue->SetCastShadow(false);
    }
    HitTime = ImpactDuration;
    ImpactCue->SetRelativeLocationAndRotation(FVector(18, 9, VisualHeight + 4), FRotator(24, 45, 0));
    ImpactCue->SetRelativeScale3D(FVector(0.18, 0.18, 0.12));
    ImpactCue->SetHiddenInGame(false);
}

void AEmpireGrayboxPiece::MulticastPlayAttackCue_Implementation(FVector_NetQuantize TargetLocation)
{
    if (!bHasVisuals || !IsUnit(Piece.Kind) || Piece.Health <= 0 || Piece.Unit == EEmpireUnitType::Farmer)
    {
        return;
    }
    FVector Aim = TargetLocation - GetActorLocation();
    Aim.Z = 0.0;
    if (Aim.IsNearlyZero())
    {
        return;
    }
    if (!AttackCue)
    {
        AttackCue = NewVisualPart(*GetRootComponent());
        AttackCue->SetStaticMesh(Cube.Get());
        AttackCue->SetMaterial(0, EmpireGrayboxVisuals::GetPaletteTint(*BaseMaterial, {255, 229, 154}));
        AttackCue->SetCastShadow(false);
    }
    AttackTarget = TargetLocation;
    AttackOrigin = GetActorLocation() + Aim.GetSafeNormal() * 27.0 + FVector(0, 0, 63);
    TravelYaw = static_cast<float>(FRotator::NormalizeAxis(Aim.Rotation().Yaw - GetActorRotation().Yaw));
    AttackTime = AttackDuration;
    AttackCue->SetHiddenInGame(false);
    UpdateAttackCue();
    RefreshVisualTick();
}

void AEmpireGrayboxPiece::UpdateAttackCue()
{
    const double Progress = 1.0 - AttackTime / AttackDuration;
    if (IsRanged(Piece))
    {
        const FVector End = AttackTarget + FVector(0, 0, 41);
        const FVector Point = FMath::Lerp(AttackOrigin, End, Progress);
        AttackCue->SetWorldLocationAndRotation(Point, (End - AttackOrigin).Rotation());
        AttackCue->SetRelativeScale3D(FVector(0.32, 0.035, 0.035));
    }
    else
    {
        const FVector Location = GetActorLocation();
        const FVector Forward = (AttackTarget - Location).GetSafeNormal2D();
        const FVector Right(-Forward.Y, Forward.X, 0);
        const FVector Point = Location + Forward * (40.0 + 14.0 * Progress) +
            Right * (24.0 - 48.0 * Progress) + FVector(0, 0, VisualHeight * 0.65);
        const FRotator Sweep(25.0, Forward.Rotation().Yaw + 35.0 - Progress * 85.0, 0.0);
        AttackCue->SetWorldLocationAndRotation(Point, Sweep);
        AttackCue->SetRelativeScale3D(FVector(0.27, 0.055, 0.045));
    }
}

void AEmpireGrayboxPiece::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (IsUnit(Piece.Kind) && Piece.Health > 0)
    {
        const FVector Location = GetActorLocation();
        const FVector Displacement = Location - LastVisualLocation;
        LastVisualLocation = Location;
        StrideHold = FMath::Max(0.0f, StrideHold - DeltaSeconds);
        if (Displacement.SizeSquared2D() > 0.25 && Displacement.SizeSquared2D() < FMath::Square(500.0))
        {
            TravelYaw = static_cast<float>(FRotator::NormalizeAxis(Displacement.Rotation().Yaw - GetActorRotation().Yaw));
            // Hold across the gaps between replicated movement updates.
            StrideHold = 0.14f;
        }
        StrideWeight = FMath::FInterpTo(StrideWeight, StrideHold > 0 ? 1.0f : 0.0f, DeltaSeconds, 13.0f);
        if (StrideWeight > 0.01f)
        {
            const float Cadence = Piece.Unit == EEmpireUnitType::Knight ? 23.0f : 17.0f;
            StridePhase = FMath::Fmod(StridePhase + Cadence * DeltaSeconds, UE_TWO_PI);
        }

        const bool bRam = Piece.Unit == EEmpireUnitType::Ram;
        const double Step = FMath::Sin(StridePhase) * StrideWeight;
        const double Hit = HitTime / ImpactDuration;
        const bool bActing = AttackTime > 0;
        const bool bArcher = IsRanged(Piece);
        const double Strike = bActing ? FMath::Sin(UE_PI * (1.0 - AttackTime / AttackDuration)) : 0.0;
        const float Facing = bActing
            ? static_cast<float>(FRotator::NormalizeAxis((AttackTarget - Location).Rotation().Yaw - GetActorRotation().Yaw))
            : TravelYaw;
        VisualYaw = FMath::FixedTurn(VisualYaw, Facing, 1080.0f * DeltaSeconds);

        if (bUsesSkeletal && SkelVisual)
        {
            VisualRoot->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator(0, VisualYaw, 0));
            LeftStride->SetRelativeLocation(FVector::ZeroVector);
            RightStride->SetRelativeLocation(FVector::ZeroVector);
            if (bUsesMounted && RiderSkelVisual)
            {
                if (bActing && RiderAttackAnim && !bAttackAnimLatched)
                {
                    RiderSkelVisual->PlayAnimation(RiderAttackAnim, false);
                    bAttackAnimLatched = true;
                    bPlayingWalk = false;
                }
                else if (!bActing)
                {
                    bAttackAnimLatched = false;
                    const bool bWantWalk = StrideHold > 0;
                    if (bWantWalk != bPlayingWalk || !SkelVisual->IsPlaying())
                    {
                        if (bWantWalk)
                        {
                            UAnimSequence* HorseMove = HorseGallopAnim ? HorseGallopAnim : HorseWalkAnim;
                            if (!HorseMove)
                            {
                                HorseMove = WalkAnim;
                            }
                            if (HorseMove)
                            {
                                SkelVisual->PlayAnimation(HorseMove, true);
                            }
                            if (RiderWalkAnim)
                            {
                                RiderSkelVisual->PlayAnimation(RiderWalkAnim, true);
                            }
                            bPlayingWalk = true;
                        }
                        else
                        {
                            if (HorseIdleAnim)
                            {
                                SkelVisual->PlayAnimation(HorseIdleAnim, true);
                            }
                            else if (IdleAnim)
                            {
                                SkelVisual->PlayAnimation(IdleAnim, true);
                            }
                            if (RiderIdleAnim)
                            {
                                RiderSkelVisual->PlayAnimation(RiderIdleAnim, true);
                            }
                            bPlayingWalk = false;
                        }
                    }
                }
            }
            else if (bActing && AttackAnim && !bAttackAnimLatched)
            {
                SkelVisual->PlayAnimation(AttackAnim, false);
                bAttackAnimLatched = true;
                bPlayingWalk = false;
            }
            else if (!bActing)
            {
                bAttackAnimLatched = false;
                const bool bWantWalk = StrideHold > 0 && WalkAnim != nullptr;
                if (bWantWalk != bPlayingWalk || !SkelVisual->IsPlaying())
                {
                    if (bWantWalk)
                    {
                        SkelVisual->PlayAnimation(WalkAnim, true);
                        bPlayingWalk = true;
                    }
                    else if (IdleAnim)
                    {
                        SkelVisual->PlayAnimation(IdleAnim, true);
                        bPlayingWalk = false;
                    }
                }
            }
        }
        else
        {
            const FVector Lunge = FRotator(0, VisualYaw, 0).Vector() * Strike * (bArcher ? -5.0 : bRam ? 16.0 : 11.0);
            const double Bob = FMath::Abs(Step) * (bRam ? 1.6 : 3.4);
            VisualRoot->SetRelativeLocationAndRotation(FVector(Lunge.X, Lunge.Y, Bob),
                FRotator(Strike * (bArcher ? 5.0 : -7.0) + Hit * 7.0, VisualYaw, Step * 3.5));
            if (!bRam)
            {
                LeftStride->SetRelativeLocation(FVector(7.0 * Step, 0, FMath::Max(0.0, 4.0 * Step)));
                RightStride->SetRelativeLocation(FVector(-7.0 * Step, 0, FMath::Max(0.0, -4.0 * Step)));
            }
        }
    }

    if (HitTime > 0)
    {
        HitTime = FMath::Max(0.0f, HitTime - DeltaSeconds);
        const double Progress = 1.0 - HitTime / ImpactDuration;
        ImpactCue->SetRelativeLocation(FVector(18 + 5 * Progress, 9, VisualHeight + 4 + 11 * Progress));
        ImpactCue->SetRelativeScale3D(FVector(0.18, 0.18, 0.12) * (1.0 - 0.8 * Progress));
        ImpactCue->SetHiddenInGame(HitTime <= 0);
    }
    if (AttackTime > 0)
    {
        AttackTime = FMath::Max(0.0f, AttackTime - DeltaSeconds);
        UpdateAttackCue();
        AttackCue->SetHiddenInGame(AttackTime <= 0);
    }
    RefreshVisualTick();
}
