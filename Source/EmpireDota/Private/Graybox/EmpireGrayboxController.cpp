#include "Graybox/EmpireGrayboxController.h"

#include "Camera/CameraTypes.h"
#include "Components/InputComponent.h"
#include "EmpireGameState.h"
#include "Engine/EngineTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Graybox/EmpireGrayboxArena.h"
#include "Graybox/EmpireGrayboxGameMode.h"
#include "Graybox/EmpireGrayboxPiece.h"
#include "Graybox/GrayboxMap.h"
#include "Graybox/GrayboxResearchUI.h"
#include "Room/EmpireRoomSubsystem.h"

namespace
{
const FKey NumberKeys[]{EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six,
    EKeys::Seven, EKeys::Eight, EKeys::Nine};

int32 NumberIndex(const FKey& Key)
{
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(NumberKeys); ++Index)
    {
        if (Key == NumberKeys[Index])
        {
            return Index;
        }
    }
    return INDEX_NONE;
}

constexpr EEmpireFacility Loadouts[]{
    EEmpireFacility::Barracks,
    EEmpireFacility::ArcheryRange,
    EEmpireFacility::Stable,
    EEmpireFacility::Workshop,
    EEmpireFacility::Castle,
};

const TCHAR* Explain(EEmpireCommandResult Result)
{
    using enum EEmpireCommandResult;
    switch (Result)
    {
    case WrongPhase: return TEXT("This is not available in the current phase.");
    case PlayerUnavailable: return TEXT("Your seat is not connected.");
    case InvalidLoadout: return TEXT("Choose a role, or train/research only for your seat's troops.");
    case SeatTaken: return TEXT("Another player has that military seat.");
    case InvalidTarget: return TEXT("Choose a valid, reachable target or a finished facility.");
    case NotOwned: return TEXT("You can only order your own units.");
    case Busy: return TEXT("That unit or facility is busy or recovering.");
    case InsufficientResources: return TEXT("Not enough resources in the shared stockpile.");
    case PopulationLimit: return TEXT("Military population limit reached.");
    case ResearchInProgress: return TEXT("That upgrade is already in progress.");
    case AlreadyResearched: return TEXT("That upgrade is already complete.");
    default: return TEXT("Invalid order.");
    }
}
}

AEmpireGrayboxController::AEmpireGrayboxController()
{
    bAutoManageActiveCameraTarget = false;
}

void AEmpireGrayboxController::BeginPlay()
{
    Super::BeginPlay();
    if (IsLocalController())
    {
        SetViewTarget(this);
        ApplyPointerMode();
        OnCommandResolved.AddDynamic(this, &AEmpireGrayboxController::OnRuleCommandResolved);
        if (auto* Room = GetGameInstance()->GetSubsystem<UEmpireRoomSubsystem>())
        {
            Room->AttachPresentation(*this);
        }
    }
}

void AEmpireGrayboxController::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearServerDirectView();
    Super::EndPlay(Reason);
}

void AEmpireGrayboxController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AEmpireGrayboxController::LeftPressed);
    InputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AEmpireGrayboxController::LeftReleased);
    InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AEmpireGrayboxController::RightPressed);
    InputComponent->BindKey(EKeys::F, IE_Pressed, this, &AEmpireGrayboxController::SelectFarmer);
    InputComponent->BindKey(EKeys::G, IE_Pressed, this, &AEmpireGrayboxController::SelectArmy);
    InputComponent->BindKey(EKeys::B, IE_Pressed, this, &AEmpireGrayboxController::ToggleBuild);
    InputComponent->BindKey(EKeys::T, IE_Pressed, this, &AEmpireGrayboxController::TrainPrimary);
    InputComponent->BindKey(EKeys::Y, IE_Pressed, this, &AEmpireGrayboxController::TrainSecondary);
    InputComponent->BindKey(EKeys::U, IE_Pressed, this, &AEmpireGrayboxController::ResearchPrimary);
    InputComponent->BindKey(EKeys::I, IE_Pressed, this, &AEmpireGrayboxController::ResearchSecondary);
    InputComponent->BindKey(EKeys::R, IE_Pressed, this, &AEmpireGrayboxController::MarkRally);
    InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AEmpireGrayboxController::FocusTeamSignal);
    InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &AEmpireGrayboxController::ToggleReady);
    InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AEmpireGrayboxController::ToggleRoomMenu);
    for (const FKey Key : {EKeys::Z, EKeys::X, EKeys::C, EKeys::V, EKeys::N})
    {
        InputComponent->BindKey(Key, IE_Pressed, this, &AEmpireGrayboxController::NationPressed);
    }
    InputComponent->BindAxisKey(EKeys::MouseWheelAxis, this, &AEmpireGrayboxController::ZoomWheel);
    InputComponent->BindAxisKey(EKeys::MouseX, this, &AEmpireGrayboxController::LookDirectX);
    InputComponent->BindAxisKey(EKeys::MouseY, this, &AEmpireGrayboxController::LookDirectY);
    for (const FKey& Key : NumberKeys)
    {
        InputComponent->BindKey(Key, IE_Pressed, this, &AEmpireGrayboxController::NumberPressed);
        InputComponent->BindKey(Key, IE_Pressed, this, &AEmpireGrayboxController::SaveControlGroup).Chord.bCtrl = true;
    }
}

void AEmpireGrayboxController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    if (!IsLocalController())
    {
        return;
    }

    auto* Room = GetGameInstance()->GetSubsystem<UEmpireRoomSubsystem>();
    if (const auto* View = GetSnapshot(); View && PresentedRound != View->RoundNumber)
    {
        PresentedRound = View->RoundNumber;
        ExitDirectView();
        Selection.Reset();
        BuildChoice = EEmpireFacility::None;
        bDragging = false;
        ResetTacticalRound();
        Focus = FVector(-1390, 0, 0);
        CameraDistance = 2350.0f;
        Feedback.Reset();
        if (Room)
        {
            Room->DismissMatchMenu();
        }
    }
    UpdateBaseAlert();
    if (Room && Room->IsMatchMenuOpen(*this))
    {
        ExitDirectView();
        return;
    }

    Selection.RemoveAll([](const auto& Piece) { return !Piece.IsValid(); });
    if (bDirectView)
    {
        TickDirectView(DeltaSeconds);
        return;
    }

    const FVector Pan(
        static_cast<int32>(IsInputKeyDown(EKeys::D)) - static_cast<int32>(IsInputKeyDown(EKeys::A)),
        static_cast<int32>(IsInputKeyDown(EKeys::S)) - static_cast<int32>(IsInputKeyDown(EKeys::W)), 0.0);
    Focus += Pan.GetSafeNormal() * (CameraDistance * 0.61 * DeltaSeconds);
    const FVector Edge = EmpireGraybox::ToWorld({EmpireGraybox::HalfWidth, EmpireGraybox::HalfHeight});
    Focus.X = FMath::Clamp(Focus.X, -Edge.X, Edge.X);
    Focus.Y = FMath::Clamp(Focus.Y, -Edge.Y, Edge.Y);
}

void AEmpireGrayboxController::CalcCamera(float, FMinimalViewInfo& OutResult)
{
    OutResult = FMinimalViewInfo{};
    if (const auto* Unit = GetDirectViewUnit())
    {
        OutResult.Location = Unit->GetActorLocation() + FVector(0, 0, EmpireGraybox::EyeHeight(Unit->GetPiece().Unit));
        OutResult.Rotation = DirectLook;
        OutResult.FOV = 85.0f;
        return;
    }
    OutResult.Rotation = FRotator(-61, -90, 0);
    OutResult.Location = Focus - OutResult.Rotation.Vector() * CameraDistance;
    OutResult.FOV = 60.0f;
}

void AEmpireGrayboxController::ZoomWheel(float Delta)
{
    if (FMath::IsNearlyZero(Delta) || !IsInMatch())
    {
        return;
    }
    // Windows can coalesce multiple physical detents before a frame.
    const int32 Steps = FMath::Clamp(FMath::RoundToInt(FMath::Abs(Delta)), 1, 16);
    for (int32 Index = 0; Index < Steps; ++Index)
    {
        const bool bWasDirect = bDirectView;
        if (Delta > 0) { ZoomIn(); } else { ZoomOut(); }
        if (bDirectView != bWasDirect) { break; }
    }
}

void AEmpireGrayboxController::ZoomIn()
{
    constexpr float Nearest = 680.0f;
    if (bDirectView)
    {
        return;
    }
    if (CameraDistance <= Nearest && BuildChoice == EEmpireFacility::None && Selection.Num() == 1)
    {
        EnterDirectView(Selection[0].Get());
        return;
    }
    CameraDistance = FMath::Max(Nearest, CameraDistance / 1.18f);
}

void AEmpireGrayboxController::ZoomOut()
{
    if (bDirectView)
    {
        ExitDirectView();
        return;
    }
    CameraDistance = FMath::Min(5700.0f, CameraDistance * 1.18f);
}

const FEmpireMatchSnapshot* AEmpireGrayboxController::GetSnapshot() const
{
    const auto* State = GetWorld()->GetGameState<AEmpireGameState>();
    return State ? &State->Snapshot : nullptr;
}

const FEmpirePlayerView* AEmpireGrayboxController::GetLocalPlayerView() const
{
    const auto* View = GetSnapshot();
    return View ? View->Players.FindByPredicate([Id = GetMatchPlayerId()](const FEmpirePlayerView& Entry)
        { return Entry.PlayerId == Id; }) : nullptr;
}

const FEmpireTeamSignal* AEmpireGrayboxController::GetPriorityTeamSignal() const
{
    const auto* State = GetWorld()->GetGameState<AEmpireGameState>();
    if (!State || State->Snapshot.Phase != EEmpireMatchPhase::InProgress)
    {
        return nullptr;
    }

    const FEmpireTeamSignal* Warning = nullptr;
    const FEmpireTeamSignal* LatestRally = nullptr;
    for (const auto& Signal : State->GetTeamSignals())
    {
        if (Signal.IsActive(State->Snapshot.ElapsedSeconds))
        {
            if (Signal.Kind == EEmpireTeamSignalKind::MainBaseUnderAttack)
            {
                return &Signal;
            }
            if (Signal.Kind == EEmpireTeamSignalKind::RaidApproaching)
            {
                Warning = &Signal;
            }
            else if (Signal.Kind == EEmpireTeamSignalKind::Rally)
            {
                LatestRally = &Signal;
            }
        }
    }
    return Warning ? Warning : LatestRally;
}

bool AEmpireGrayboxController::IsInMatch() const
{
    const auto* View = GetSnapshot();
    const auto* Room = GetGameInstance()->GetSubsystem<UEmpireRoomSubsystem>();
    return View && View->Phase == EEmpireMatchPhase::InProgress && !(Room && Room->IsMatchMenuOpen(*this));
}

AEmpireGrayboxPiece* AEmpireGrayboxController::PieceUnderCursor() const
{
    FHitResult Hit;
    return GetHitResultUnderCursorByChannel(UEngineTypes::ConvertToTraceType(ECC_Visibility), false, Hit)
        ? Cast<AEmpireGrayboxPiece>(Hit.GetActor()) : nullptr;
}

bool AEmpireGrayboxController::CellUnderCursor(FIntPoint& Cell) const
{
    FVector Origin, Direction;
    if (!DeprojectMousePositionToWorld(Origin, Direction) || Direction.Z >= -0.001)
    {
        return false;
    }
    const FVector Point = Origin - (Origin.Z / Direction.Z) * Direction;
    Cell = EmpireGraybox::ToCell(Point);
    return EmpireGraybox::InBounds(Cell);
}

bool AEmpireGrayboxController::CanSelect(const AEmpireGrayboxPiece& Piece) const
{
    const auto& State = Piece.GetPiece();
    return State.Kind == EEmpirePieceKind::FriendlyUnit && State.PlayerId == GetMatchPlayerId() && State.Health > 0;
}

bool AEmpireGrayboxController::IsSelected(const AEmpireGrayboxPiece& Piece) const
{
    return Selection.ContainsByPredicate([&Piece](const auto& Weak) { return Weak.Get() == &Piece; });
}

void AEmpireGrayboxController::Select(AEmpireGrayboxPiece* Piece)
{
    Selection.Reset();
    if (Piece)
    {
        Selection.Add(Piece);
    }
}

void AEmpireGrayboxController::SelectFarmer()
{
    if (bDirectView || !IsInMatch())
    {
        return;
    }
    const auto* Me = GetLocalPlayerView();
    for (TActorIterator<AEmpireGrayboxPiece> It(GetWorld()); Me && It; ++It)
    {
        if (CanSelect(**It) && It->GetPiece().RuleId == Me->FarmerId)
        {
            Select(*It);
            return;
        }
    }
    Select(nullptr);
    ShowFeedback(TEXT("No farmer is available."), true);
}

void AEmpireGrayboxController::SelectArmy()
{
    if (bDirectView || !IsInMatch())
    {
        return;
    }
    Selection.Reset();
    for (TActorIterator<AEmpireGrayboxPiece> It(GetWorld()); It; ++It)
    {
        if (CanSelect(**It) && It->GetPiece().Unit != EEmpireUnitType::Farmer)
        {
            Selection.Add(*It);
        }
    }
}

void AEmpireGrayboxController::LeftPressed()
{
    if (bDirectView)
    {
        ServerAimDirect(DirectEpoch, DirectLook.Vector());
        return;
    }
    if (IsInMatch())
    {
        bDragging = GetMousePosition(DragStart.X, DragStart.Y) && !HandleTacticalPointer(DragStart, true);
    }
}

void AEmpireGrayboxController::LeftReleased()
{
    if (!bDragging)
    {
        return;
    }
    bDragging = false;
    FVector2D End;
    if (!IsInMatch() || !GetMousePosition(End.X, End.Y) || HandleTacticalPointer(End))
    {
        return;
    }
    if (BuildChoice != EEmpireFacility::None)
    {
        auto* Plot = PieceUnderCursor();
        const auto* Me = GetLocalPlayerView();
        if (Me && Me->FarmerId > 0 && Plot && Plot->GetPiece().Kind == EEmpirePieceKind::Plot)
        {
            FEmpireWorldOrder Order;
            Order.Action = EEmpireWorldAction::Construct;
            Order.UnitIds.Add(Me->FarmerId);
            Order.Target = Plot;
            Order.Facility = BuildChoice;
            BuildChoice = EEmpireFacility::None;
            Select(Plot);
            ServerIssueWorldOrder(Order);
        }
        else
        {
            ShowFeedback(TEXT("Click an empty plot or press B to cancel."), true);
        }
        return;
    }
    if ((End - DragStart).SizeSquared() < 64.0)
    {
        Select(PieceUnderCursor());
        return;
    }

    Selection.Reset();
    const FBox2D Bounds(FVector2D(FMath::Min(End.X, DragStart.X), FMath::Min(End.Y, DragStart.Y)),
        FVector2D(FMath::Max(End.X, DragStart.X), FMath::Max(End.Y, DragStart.Y)));
    for (TActorIterator<AEmpireGrayboxPiece> It(GetWorld()); It && Selection.Num() < EmpireGraybox::MaxSelection; ++It)
    {
        FVector2D Screen;
        if (CanSelect(**It) && ProjectWorldLocationToScreen(It->GetActorLocation(), Screen, true) &&
            Bounds.IsInsideOrOn(Screen))
        {
            Selection.Add(*It);
        }
    }
}

void AEmpireGrayboxController::RightPressed()
{
    if (bDirectView || !IsInMatch())
    {
        return;
    }
    if (BuildChoice != EEmpireFacility::None)
    {
        BuildChoice = EEmpireFacility::None;
        return;
    }
    FVector2D Cursor;
    if (GetMousePosition(Cursor.X, Cursor.Y) && HandleTacticalPointer(Cursor))
    {
        return;
    }

    FEmpireWorldOrder Order;
    bool bHasGuard = false;
    for (const auto& Weak : Selection)
    {
        if (const auto* Piece = Weak.Get(); Piece && CanSelect(*Piece))
        {
            Order.UnitIds.Add(Piece->GetPiece().RuleId);
            bHasGuard |= Piece->GetPiece().Unit == EEmpireUnitType::Guard;
        }
    }
    if (Order.UnitIds.IsEmpty())
    {
        ShowFeedback(TEXT("Select your farmer (F) or army (G) first."), true);
        return;
    }

    Order.Action = EEmpireWorldAction::Move;
    if (auto* Target = PieceUnderCursor())
    {
        switch (Target->GetPiece().Kind)
        {
        case EEmpirePieceKind::Resource: Order.Action = EEmpireWorldAction::Gather; break;
        case EEmpirePieceKind::FriendlyBase: Order.Action = EEmpireWorldAction::Deliver; break;
        case EEmpirePieceKind::FriendlyUnit:
            if (bHasGuard && Target->GetPiece().PlayerId != GetMatchPlayerId())
            {
                Order.Action = EEmpireWorldAction::Escort;
            }
            break;
        case EEmpirePieceKind::EnemyBase:
        case EEmpirePieceKind::EnemyUnit:
        case EEmpirePieceKind::Outpost: Order.Action = EEmpireWorldAction::Attack; break;
        default: break;
        }
        Order.Target = Target;
    }
    if (Order.Action != EEmpireWorldAction::Move || CellUnderCursor(Order.Destination))
    {
        ServerIssueWorldOrder(Order);
    }
    else
    {
        ShowFeedback(TEXT("Choose a destination inside the map."), true);
    }
}

void AEmpireGrayboxController::ToggleBuild()
{
    if (bDirectView)
    {
        return;
    }
    if (BuildChoice != EEmpireFacility::None)
    {
        BuildChoice = EEmpireFacility::None;
        return;
    }
    if (IsInMatch())
    {
        const auto* Me = GetLocalPlayerView();
        if (Me && Me->FarmerId > 0)
        {
            SelectFarmer();
            BuildChoice = Me->Seat;
        }
        else
        {
            ShowFeedback(TEXT("Wait for your farmer to return."), true);
        }
    }
}

void AEmpireGrayboxController::NumberPressed(FKey Key)
{
    const int32 Index = NumberIndex(Key);
    if (Index == INDEX_NONE)
    {
        return;
    }
    const auto* View = GetSnapshot();
    if (View && !View->bFrontMenu && View->Phase == EEmpireMatchPhase::Lobby && Index < UE_ARRAY_COUNT(Loadouts))
    {
        FEmpireCommand Order;
        Order.Kind = EEmpireCommandKind::ChooseLoadout;
        Order.Seat = Loadouts[Index];
        ServerSubmitCommand(Order);
    }
    else if (IsInMatch() && BuildChoice != EEmpireFacility::None)
    {
        if (Index < 5)
        {
            BuildChoice = static_cast<EEmpireFacility>(static_cast<int32>(EEmpireFacility::Barracks) + Index);
        }
    }
    else
    {
        UseControlGroup(Index, false);
    }
}

void AEmpireGrayboxController::NationPressed(FKey Key)
{
    const auto* View = GetSnapshot();
    if (!View || View->bFrontMenu || View->Phase != EEmpireMatchPhase::Lobby)
    {
        return;
    }
    EEmpireNation Choice = EEmpireNation::None;
    if (Key == EKeys::Z) { Choice = EEmpireNation::France; }
    else if (Key == EKeys::X) { Choice = EEmpireNation::Britain; }
    else if (Key == EKeys::C) { Choice = EEmpireNation::China; }
    else if (Key == EKeys::V) { Choice = EEmpireNation::HolyRoman; }
    else if (Key == EKeys::N) { Choice = EEmpireNation::Saracen; }
    if (Choice == EEmpireNation::None)
    {
        return;
    }
    FEmpireCommand Order;
    Order.Kind = EEmpireCommandKind::ChooseNation;
    Order.Nation = Choice;
    ServerSubmitCommand(Order);
}

void AEmpireGrayboxController::SaveControlGroup(FKey Key)
{
    if (const int32 Index = NumberIndex(Key); Index != INDEX_NONE)
    {
        UseControlGroup(Index, true);
    }
}

void AEmpireGrayboxController::ToggleReady()
{
    const auto* View = GetSnapshot();
    const auto* Me = GetLocalPlayerView();
    if (View && Me && View->Phase == EEmpireMatchPhase::Lobby)
    {
        FEmpireCommand Order;
        Order.Kind = EEmpireCommandKind::SetReady;
        Order.bReady = !Me->bReady;
        ServerSubmitCommand(Order);
    }
    else if (HasAuthority() && View &&
        (View->Phase == EEmpireMatchPhase::Victory || View->Phase == EEmpireMatchPhase::Defeat))
    {
        ServerReturnToRoom(View->RoundNumber);
    }
}

void AEmpireGrayboxController::ToggleRoomMenu()
{
    if (bDirectView)
    {
        ExitDirectView();
        return;
    }
    if (auto* Room = GetGameInstance()->GetSubsystem<UEmpireRoomSubsystem>(); Room && Room->HasPresentation(*this))
    {
        bDragging = false;
        Room->ToggleMatchMenu();
    }
}

void AEmpireGrayboxController::TrainPrimary()
{
    TrainAtSlot(0);
}

void AEmpireGrayboxController::TrainSecondary()
{
    TrainAtSlot(1);
}

void AEmpireGrayboxController::TrainAtSlot(int32 Slot)
{
    const auto* Piece = Selection.Num() == 1 ? Selection[0].Get() : nullptr;
    const auto* Me = GetLocalPlayerView();
    if (bDirectView || !IsInMatch() || !Me)
    {
        return;
    }
    if (!Piece || Piece->GetPiece().Kind != EEmpirePieceKind::Facility || Piece->GetPiece().Facility != Me->Seat)
    {
        ShowFeedback(TEXT("Select your military facility to train."), true);
        return;
    }
    const auto Troop = static_cast<EEmpireUnitType>(empire::rules::catalog::TrainableTroopAt(
        static_cast<empire::rules::Facility>(Me->Seat), Slot));
    if (Troop == EEmpireUnitType::None)
    {
        ShowFeedback(TEXT("This seat has one troop."), true);
        return;
    }

    FEmpireCommand Order;
    Order.Kind = EEmpireCommandKind::Train;
    Order.Troop = Troop;
    Order.BuildingId = Piece->GetPiece().RuleId;
    ServerSubmitCommand(Order);
}

void AEmpireGrayboxController::ResearchPrimary()
{
    ResearchAtIndex(0);
}

void AEmpireGrayboxController::ResearchSecondary()
{
    ResearchAtIndex(1);
}

void AEmpireGrayboxController::ResearchAtIndex(int32 Index)
{
    const auto* Piece = Selection.Num() == 1 ? Selection[0].Get() : nullptr;
    const auto* Me = GetLocalPlayerView();
    if (bDirectView || !IsInMatch() || !Me)
    {
        return;
    }
    const auto* Upgrade = Piece
        ? EmpireGraybox::ResearchForSelection(Piece->GetPiece(), Me->Seat, Index) : nullptr;
    if (!Upgrade)
    {
        ShowFeedback(TEXT("Select the Main Base or your seat's facility to research."), true);
        return;
    }

    FEmpireCommand Order;
    Order.Kind = EEmpireCommandKind::Research;
    Order.Upgrade = static_cast<EEmpireTechnology>(Upgrade->Type);
    Order.BuildingId = Piece->GetPiece().RuleId;
    ServerSubmitCommand(Order);
}

void AEmpireGrayboxController::MarkRally()
{
    if (bDirectView || !IsInMatch())
    {
        return;
    }
    FVector2D Cursor;
    if (GetMousePosition(Cursor.X, Cursor.Y) && HandleTacticalPointer(Cursor))
    {
        return;
    }
    FIntPoint Cell;
    if (CellUnderCursor(Cell))
    {
        ServerPlaceRallyMarker(Cell);
    }
    else
    {
        ShowFeedback(TEXT("Point at the battlefield to mark a rally."), true);
    }
}

void AEmpireGrayboxController::FocusTeamSignal()
{
    if (IsInMatch())
    {
        const auto* Signal = GetPriorityTeamSignal();
        ExitDirectView();
        FVector HomeFocus = EmpireGraybox::ToWorld(EmpireGraybox::Home);
        if (const auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGrayboxGameMode>())
        {
            if (const auto* Arena = Mode->GetArena())
            {
                HomeFocus = EmpireGraybox::ToWorld(Arena->GetLayout().Home);
            }
        }
        Focus = Signal ? Signal->Location : HomeFocus;
    }
}

void AEmpireGrayboxController::ServerPlaceRallyMarker_Implementation(FIntPoint Cell)
{
    auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGrayboxGameMode>();
    auto* Arena = Mode ? Mode->GetArena() : nullptr;
    ClientRallyMarkerResolved(Arena ? Arena->PlaceRallyMarker(*this, Cell) : EEmpireCommandResult::WrongPhase);
}

void AEmpireGrayboxController::ClientRallyMarkerResolved_Implementation(EEmpireCommandResult Result)
{
    using enum EEmpireCommandResult;
    switch (Result)
    {
    case Accepted: ShowFeedback(TEXT("Rally marker shared with the team.")); break;
    case Busy: ShowFeedback(TEXT("Wait before replacing your rally marker."), true); break;
    case InvalidTarget: ShowFeedback(TEXT("Point at the battlefield to mark a rally."), true); break;
    default: ShowFeedback(Explain(Result), true); break;
    }
}

void AEmpireGrayboxController::ServerIssueWorldOrder_Implementation(const FEmpireWorldOrder& Order)
{
    auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGrayboxGameMode>();
    auto* Arena = Mode ? Mode->GetArena() : nullptr;
    const auto Result = Arena ? Arena->IssueOrder(*this, Order) : EEmpireCommandResult::WrongPhase;
    ClientWorldOrderResolved(Order.Action, Result);
}

void AEmpireGrayboxController::ClientWorldOrderResolved_Implementation(
    EEmpireWorldAction Action, EEmpireCommandResult Result)
{
    WorldOrderResolved.Broadcast(Action, Result);
    if (Result != EEmpireCommandResult::Accepted)
    {
        ShowFeedback(Explain(Result), true);
        return;
    }
    switch (Action)
    {
    case EEmpireWorldAction::Construct: ShowFeedback(TEXT("Farmer heading to the plot.")); break;
    case EEmpireWorldAction::Gather: ShowFeedback(TEXT("Gathering: resources count when delivered.")); break;
    case EEmpireWorldAction::Deliver: ShowFeedback(TEXT("Farmer returning to the Main Base.")); break;
    case EEmpireWorldAction::Attack: ShowFeedback(TEXT("Attack ordered.")); break;
    case EEmpireWorldAction::Escort: ShowFeedback(TEXT("Guard escorting ally: shares nearby ranged hits.")); break;
    default: ShowFeedback(TEXT("Move ordered.")); break;
    }
}

void AEmpireGrayboxController::ClientConstructionResolved_Implementation(EEmpireCommandResult Result)
{
    const bool bAccepted = Result == EEmpireCommandResult::Accepted;
    ShowFeedback(bAccepted ? TEXT("Construction started.") : Explain(Result), !bAccepted);
}

void AEmpireGrayboxController::OnRuleCommandResolved(EEmpireCommandKind Kind, EEmpireCommandResult Result)
{
    if (Result != EEmpireCommandResult::Accepted)
    {
        ShowFeedback(Explain(Result), true);
        return;
    }
    switch (Kind)
    {
    case EEmpireCommandKind::ChooseLoadout: ShowFeedback(TEXT("Role selected. Choose a nation, then press Enter.")); break;
    case EEmpireCommandKind::ChooseNation: ShowFeedback(TEXT("Nation selected. Press Enter when ready.")); break;
    case EEmpireCommandKind::SetReady: Feedback.Reset(); break;
    case EEmpireCommandKind::Train: ShowFeedback(TEXT("Training started.")); break;
    case EEmpireCommandKind::Research: ShowFeedback(TEXT("Research started.")); break;
    default: break;
    }
}

void AEmpireGrayboxController::ShowFeedback(FString Message, bool bError)
{
    Feedback = MoveTemp(Message);
    FeedbackUntil = GetWorld()->GetRealTimeSeconds() + 4.0;
    bFeedbackError = bError;
}

FString AEmpireGrayboxController::GetRoomFeedback() const
{
    return FeedbackUntil > GetWorld()->GetRealTimeSeconds() ? Feedback : FString();
}
