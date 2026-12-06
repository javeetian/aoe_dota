#include "Graybox/EmpireGrayboxPiece.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

AEmpireGrayboxPiece::AEmpireGrayboxPiece()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    SetReplicateMovement(true);
    SetNetUpdateFrequency(20.0f);

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shape"));
    Mesh->SetupAttachment(GetRootComponent());
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
    Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereAsset(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialAsset(
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Cube = CubeAsset.Object;
    Sphere = SphereAsset.Object;
    Cylinder = CylinderAsset.Object;
    BaseMaterial = MaterialAsset.Object;
}

void AEmpireGrayboxPiece::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AEmpireGrayboxPiece, Piece);
}

FVector AEmpireGrayboxPiece::GetLabelLocation() const
{
    return GetActorLocation() + FVector(0, 0, Mesh->GetRelativeLocation().Z * 2.0 + 14.0);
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
    if (Presented.Kind == Piece.Kind && Presented.Unit == Piece.Unit && Presented.EnemyRole == Piece.EnemyRole &&
        Presented.Resource == Piece.Resource && Presented.bConstructing == Piece.bConstructing &&
        (Presented.ResourceLeft > 0) == (Piece.ResourceLeft > 0))
    {
        return;
    }
    Presented = Piece;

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
    if (!Tint && BaseMaterial)
    {
        Tint = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        Mesh->SetMaterial(0, Tint);
    }
    if (Tint)
    {
        Tint->SetVectorParameterValue(TEXT("Color"), Color);
    }
}
