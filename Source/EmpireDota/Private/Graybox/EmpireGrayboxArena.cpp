#include "Graybox/EmpireGrayboxArena.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "EmpireGameMode.h"
#include "EmpireGameState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/EmpireGrayboxGameMode.h"
#include "Graybox/EmpireGrayboxVisuals.h"
#include "Graybox/EmpireMapCatalog.h"
#include "Graybox/GrayboxMap.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
FEmpirePieceState Structure(EEmpirePieceKind Kind, int32 Health)
{
    FEmpirePieceState State;
    State.Kind = Kind;
    State.Health = Health;
    State.MaxHealth = Health;
    return State;
}
}

AEmpireGrayboxArena::AEmpireGrayboxArena()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 0.05f;

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    Ground = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Field"));
    Ridge = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Ridge"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    BasicMaterial = Material.Object;
    for (UInstancedStaticMeshComponent* Model : {Ground.Get(), Ridge.Get()})
    {
        Model->SetupAttachment(GetRootComponent());
        Model->SetStaticMesh(Cube.Object);
        Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Model->SetCanEverAffectNavigation(false);
    }

    auto* Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("KeyLight"));
    Sun->SetupAttachment(GetRootComponent());
    Sun->SetMobility(EComponentMobility::Movable);
    Sun->SetRelativeRotation(FRotator(-60, -35, 0));
    Sun->SetIntensity(4.0f);
    Sun->SetForwardShadingPriority(1);
    Sun->SetAtmosphereSunLight(true);

    auto* Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Daylight"));
    Atmosphere->SetupAttachment(GetRootComponent());

    auto* Fill = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("FillLight"));
    Fill->SetupAttachment(GetRootComponent());
    Fill->SetMobility(EComponentMobility::Movable);
    Fill->SetRelativeRotation(FRotator(-48, 150, 0));
    Fill->SetIntensity(1.0f);
    Fill->SetCastShadows(false);
}

void AEmpireGrayboxArena::BeginPlay()
{
    Super::BeginPlay();
    const auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGrayboxGameMode>();
    Layout = EmpireMapCatalog::Resolve(Mode ? Mode->GetSelectedMapId() : TEXT("stonepass"));
    bFiveSeatScenario = Mode && Mode->UsesFiveSeatScenario();
    BuildScenery();
    SetActorTickEnabled(HasAuthority());
    if (HasAuthority())
    {
        SpawnBoardActors();
    }
}

void AEmpireGrayboxArena::DestroyBoard()
{
    check(HasAuthority());
    SetActorTickEnabled(false);
    for (TActorIterator<AEmpireGrayboxPiece> It(GetWorld()); It; ++It)
    {
        if (It->GetOwner() == this)
        {
            It->Destroy();
        }
    }
    Destroy();
}

void AEmpireGrayboxArena::BuildScenery()
{
    using namespace EmpireGraybox;
    if (!FApp::CanEverRender() || IsNetMode(NM_DedicatedServer))
    {
        return;
    }
    const FVector Scale((2 * Layout.HalfWidth + 1) * Layout.CellSize / 100.0,
        (2 * Layout.HalfHeight + 1) * Layout.CellSize / 100.0, 0.30);
    Ground->AddInstance(FTransform(FQuat::Identity, FVector(0, 0, -15), Scale));
    for (const FIntPoint Cell : Layout.RidgeCells)
    {
        Ridge->AddInstance(FTransform(FQuat::Identity, ToWorld(Cell) + FVector(0, 0, 58),
            FVector(1.64, 1.77, 1.16)));
    }

    if (BasicMaterial)
    {
        auto* Grass = UMaterialInstanceDynamic::Create(BasicMaterial, this);
        Grass->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.20f, 0.29f, 0.20f));
        Ground->SetMaterial(0, Grass);
        auto* Rock = UMaterialInstanceDynamic::Create(BasicMaterial, this);
        Rock->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.16f, 0.22f, 0.29f));
        Ridge->SetMaterial(0, Rock);
        EmpireGrayboxVisuals::AddTerrainDressing(*Ground, *BasicMaterial);
    }
}

AEmpireGrayboxPiece* AEmpireGrayboxArena::SpawnPiece(FIntPoint Cell, const FEmpirePieceState& State)
{
    FActorSpawnParameters Parameters;
    Parameters.Owner = this;
    Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Piece = GetWorld()->SpawnActor<AEmpireGrayboxPiece>(EmpireGraybox::ToWorld(Cell),
        FRotator::ZeroRotator, Parameters);
    if (Piece)
    {
        Piece->SetPiece(State);
    }
    return Piece;
}

void AEmpireGrayboxArena::SpawnBoardActors()
{
    using namespace EmpireGraybox;
    for (const FIntPoint Cell : Layout.RidgeCells)
    {
        BlockedCells.Add(Cell);
    }
    for (const FIntPoint Cell : Layout.ExtraBlocked)
    {
        BlockedCells.Add(Cell);
    }

    BlockedCells.Add(Layout.Home);
    BlockedCells.Add(Layout.Enemy);
    BlockedCells.Add(Layout.Outpost);
    const FEmpireMapScenario& Scenario = bFiveSeatScenario ? Layout.FiveSeat : Layout.Rapid;
    MainBase = SpawnPiece(Layout.Home, Structure(EEmpirePieceKind::FriendlyBase, Layout.FriendlyBaseHealth));
    SpawnPiece(Layout.Enemy, Structure(EEmpirePieceKind::EnemyBase, Scenario.EnemyBaseHealth));
    Sentry = SpawnPiece(Layout.Outpost, Structure(EEmpirePieceKind::Outpost, Scenario.OutpostHealth));

    for (const FIntPoint Plot : Layout.Plots)
    {
        if (auto* Site = SpawnPiece(Plot, Structure(EEmpirePieceKind::Plot, 0)))
        {
            BlockedCells.Add(Plot);
            PlotActors.Add(Site);
        }
    }
    for (const FEmpireMapResource& Site : Layout.Resources)
    {
        FEmpirePieceState Resource;
        Resource.Kind = EEmpirePieceKind::Resource;
        Resource.Resource = Site.Type;
        Resource.ResourceLeft = bFiveSeatScenario ? Site.FiveSeatQuantity : Site.Quantity;
        const FIntPoint Cell = bFiveSeatScenario ? Site.FiveSeatCell : Site.Cell;
        if (SpawnPiece(Cell, Resource))
        {
            BlockedCells.Add(Cell);
        }
    }
    const TArray<FEmpireMapGarrison>& Wave = bFiveSeatScenario && Layout.GarrisonFiveSeat.Num() > 0
        ? Layout.GarrisonFiveSeat : Layout.Garrison;
    for (const FEmpireMapGarrison& Entry : Wave)
    {
        SpawnEnemy(Entry.Cell, Entry.Role, false);
    }
    NextRaidSecond = Scenario.FirstRaidSecond;
}

void AEmpireGrayboxArena::SpawnEnemy(FIntPoint Cell, EEmpireEnemyRole EnemyRole, bool bRaid)
{
    FEmpirePieceState State;
    State.Kind = EEmpirePieceKind::EnemyUnit;
    State.EnemyRole = EnemyRole;
    State.Health = State.MaxHealth = EmpireGraybox::CombatStyle(State).Health;
    if (auto* Piece = SpawnPiece(Cell, State))
    {
        auto& Agent = Agents.Add(Piece);
        Agent.Destination = Cell; // Home position for defenders.
        Agent.bRaider = bRaid;
        if (bRaid)
        {
            Agent.Action = EEmpireWorldAction::Attack;
            Agent.Target = MainBase;
        }
    }
}

FIntPoint AEmpireGrayboxArena::SpawnNear(FIntPoint Cell, int32 Choice) const
{
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const FIntPoint Candidate = Cell + EmpireGraybox::Directions[(Choice + Index) % 4];
        if (IsPassable(Candidate))
        {
            return Candidate;
        }
    }
    return Layout.FarmSpawns.Num() > 0 ? Layout.FarmSpawns[0] : EmpireGraybox::FarmSpawns[0];
}

const FEmpireMatchSnapshot* AEmpireGrayboxArena::Snapshot() const
{
    if (const auto* State = GetWorld()->GetGameState<AEmpireGameState>())
    {
        return &State->Snapshot;
    }
    return nullptr;
}

void AEmpireGrayboxArena::Reconcile(const FEmpireMatchSnapshot& View)
{
    using namespace EmpireGraybox;
    auto* GameState = GetWorld()->GetGameState<AEmpireGameState>();
    if (auto* Base = MainBase.Get(); Base && Base->GetPiece().RuleId == 0)
    {
        if (const auto* Main = View.Buildings.FindByPredicate([](const FEmpireBuildingView& Entry)
            { return Entry.Type == EEmpireFacility::MainBase; }))
        {
            auto State = Base->GetPiece();
            State.RuleId = Main->BuildingId;
            State.Facility = EEmpireFacility::MainBase;
            Base->SetPiece(State);
        }
    }

    for (const auto& Entry : PlotActors)
    {
        auto* Plot = Entry.Get();
        if (!Plot || Plot->GetPiece().RuleId == 0)
        {
            continue;
        }
        auto State = Plot->GetPiece();
        const auto* Building = View.Buildings.FindByPredicate([Id = State.RuleId](const FEmpireBuildingView& B)
            { return B.BuildingId == Id; });
        if (!Building)
        {
            Plot->SetPiece(Structure(EEmpirePieceKind::Plot, 0));
        }
        else if (State.bConstructing != (Building->ConstructionSeconds > 0))
        {
            State.bConstructing = Building->ConstructionSeconds > 0;
            Plot->SetPiece(State);
        }
    }

    for (auto It = FriendlyUnits.CreateIterator(); It; ++It)
    {
        auto* Body = It.Value().Get();
        const int32 Id = It.Key();
        if (!Body || !View.Units.ContainsByPredicate([Id](const FEmpireUnitView& U) { return U.UnitId == Id; }))
        {
            if (Body)
            {
                Body->Destroy();
            }
            It.RemoveCurrent();
        }
    }

    for (const auto& Unit : View.Units)
    {
        if (FriendlyUnits.Contains(Unit.UnitId))
        {
            continue;
        }

        const int32 PlayerIndex = View.Players.IndexOfByPredicate([Id = Unit.OwnerId](const FEmpirePlayerView& P)
            { return P.PlayerId == Id; });
        const int32 SpawnIndex = FMath::Clamp(PlayerIndex, 0, FMath::Max(0, Layout.FarmSpawns.Num() - 1));
        FIntPoint Cell = Layout.FarmSpawns.Num() > 0 ? Layout.FarmSpawns[SpawnIndex] : EmpireGraybox::FarmSpawns[0];
        if (Unit.SpawnBuildingId > 0)
        {
            for (const auto& Entry : PlotActors)
            {
                if (const auto* Plot = Entry.Get(); Plot && Plot->GetPiece().RuleId == Unit.SpawnBuildingId)
                {
                    Cell = SpawnNear(ToCell(Plot->GetActorLocation()), Unit.UnitId % 4);
                    break;
                }
            }
        }

        auto State = Structure(EEmpirePieceKind::FriendlyUnit, UnitStyle(Unit.Type).Health);
        State.Unit = Unit.Type;
        State.RuleId = Unit.UnitId;
        State.PlayerId = Unit.OwnerId;
        if (PlayerIndex != INDEX_NONE)
        {
            State.Nation = View.Players[PlayerIndex].Nation;
        }
        if (auto* Body = SpawnPiece(Cell, State))
        {
            FriendlyUnits.Add(Unit.UnitId, Body);
            Agents.Add(Body);
            if (GameState && Unit.Type != EEmpireUnitType::Farmer)
            {
                GameState->RecordMilitarySpawnFromAuthority(Unit);
            }
        }
    }
}

bool AEmpireGrayboxArena::IsBusyFarmer(int32 UnitId, const FEmpireMatchSnapshot& View) const
{
    return View.Buildings.ContainsByPredicate([UnitId](const FEmpireBuildingView& B)
        { return B.BuilderId == UnitId && B.ConstructionSeconds > 0; });
}

EEmpireCommandResult AEmpireGrayboxArena::IssueOrder(AEmpireGrayboxController& Player, const FEmpireWorldOrder& Order)
{
    using enum EEmpireCommandResult;
    const auto* View = Snapshot();
    const auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGameMode>();
    if (!HasAuthority() || !Mode || !View || View->Phase != EEmpireMatchPhase::InProgress)
    {
        return WrongPhase;
    }
    if (Order.UnitIds.IsEmpty() || Order.UnitIds.Num() > EmpireGraybox::MaxSelection)
    {
        return InvalidCommand;
    }

    AEmpireGrayboxPiece* Target = Order.Target;
    if (Order.Action == EEmpireWorldAction::Move)
    {
        if (!IsPassable(Order.Destination))
        {
            return InvalidTarget;
        }
    }
    else
    {
        if (!IsValid(Target) || Target->GetOwner() != this)
        {
            return InvalidTarget;
        }
        const auto& To = Target->GetPiece();
        switch (Order.Action)
        {
        case EEmpireWorldAction::Gather:
            if (To.Kind != EEmpirePieceKind::Resource || To.ResourceLeft <= 0) { return InvalidTarget; }
            break;
        case EEmpireWorldAction::Deliver:
            if (Target != MainBase.Get() || To.Health <= 0) { return InvalidTarget; }
            break;
        case EEmpireWorldAction::Construct:
            if (To.Kind != EEmpirePieceKind::Plot || Order.UnitIds.Num() != 1 ||
                !EmpireGraybox::IsFacility(Order.Facility)) { return InvalidTarget; }
            break;
        case EEmpireWorldAction::Attack:
            if ((To.Kind != EEmpirePieceKind::EnemyBase && To.Kind != EEmpirePieceKind::EnemyUnit &&
                To.Kind != EEmpirePieceKind::Outpost) || To.Health <= 0) { return InvalidTarget; }
            break;
        case EEmpireWorldAction::Escort:
            if (To.Kind != EEmpirePieceKind::FriendlyUnit || To.Health <= 0 ||
                To.PlayerId == Player.GetMatchPlayerId()) { return InvalidTarget; }
            break;
        default: return InvalidCommand;
        }
    }

    for (const int32 Id : Order.UnitIds)
    {
        if (!Mode->CanCommandUnit(&Player, Id))
        {
            return NotOwned;
        }
    }

    bool bAssigned = false;
    bool bBusy = false;
    for (const int32 Id : Order.UnitIds)
    {
        const auto* Weak = FriendlyUnits.Find(Id);
        auto* Body = Weak ? Weak->Get() : nullptr;
        auto* Agent = Body ? Agents.Find(Body) : nullptr;
        if (!Agent)
        {
            continue;
        }
        if (IsBusyFarmer(Id, *View))
        {
            bBusy = true;
            continue;
        }
        const auto Unit = Body->GetPiece().Unit;
        const bool bFarmer = Unit == EEmpireUnitType::Farmer;
        const bool bWorking = Order.Action == EEmpireWorldAction::Gather || Order.Action == EEmpireWorldAction::Construct ||
            Order.Action == EEmpireWorldAction::Deliver;
        if ((bWorking && !bFarmer) || (Order.Action == EEmpireWorldAction::Attack && bFarmer) ||
            (Order.Action == EEmpireWorldAction::Escort && Unit != EEmpireUnitType::Guard))
        {
            continue;
        }

        Agent->Action = Order.Action;
        Agent->Target = Order.Action == EEmpireWorldAction::Move ? nullptr : Target;
        Agent->Destination = Order.Destination;
        Agent->BuildType = Order.Facility;
        Agent->WorkTime = 0;
        Agent->bHasPath = false;
        Agent->Steering = FVector2D::ZeroVector;
        Agent->SteeringPlayer.Reset();
        if (Unit == EEmpireUnitType::Guard)
        {
            SetEscortTarget(*Body, Order.Action == EEmpireWorldAction::Escort ? Target->GetPiece().RuleId : 0);
        }
        bAssigned = true;
    }
    return bAssigned ? Accepted : bBusy ? Busy : InvalidTarget;
}

void AEmpireGrayboxArena::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* View = Snapshot();
    if (!HasAuthority() || !View || View->Phase == EEmpireMatchPhase::Lobby)
    {
        return;
    }

    Reconcile(*View);
    if (View->Phase != EEmpireMatchPhase::InProgress)
    {
        return;
    }
    StepRaid(View->ElapsedSeconds);
    const float Step = FMath::Min(DeltaSeconds, 0.25f);
    for (auto It = Agents.CreateIterator(); It; ++It)
    {
        auto* Body = It.Key().Get();
        if (!Body || Body->IsActorBeingDestroyed())
        {
            It.RemoveCurrent();
        }
        else if (Body->GetPiece().Health > 0)
        {
            StepAgent(*Body, It.Value(), Step);
            const auto& Piece = Body->GetPiece();
            const auto& Agent = It.Value();
            const auto Activity = Agent.Steering.IsNearlyZero() ? Agent.Action : EEmpireWorldAction::Move;
            if (Piece.Unit == EEmpireUnitType::Farmer && Piece.FarmerAction != Activity)
            {
                auto Worker = Piece;
                Worker.FarmerAction = Activity;
                Body->SetPiece(Worker);
            }
        }
        if (View->Phase != EEmpireMatchPhase::InProgress)
        {
            return;
        }
    }
    StepOutpost(Step);
}
