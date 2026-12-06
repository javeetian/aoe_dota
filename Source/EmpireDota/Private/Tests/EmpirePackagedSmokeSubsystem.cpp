#include "Tests/EmpirePackagedSmokeSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "Containers/Ticker.h"
#include "EmpireGameState.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/EmpireGrayboxGameMode.h"
#include "Graybox/EmpireGrayboxPiece.h"
#include "Graybox/GrayboxMap.h"
#include "HAL/PlatformProperties.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogEmpirePackagedSmoke, Log, All);

namespace
{
const FIntPoint SmokeMoveCell{-8, 2};
const FIntPoint SmokePlotCell = EmpireGraybox::Plots[1];

AEmpireGrayboxPiece* FindSmokePiece(UWorld& World, EEmpirePieceKind Kind, int32 RuleId = 0)
{
    for (TActorIterator<AEmpireGrayboxPiece> It(&World); It; ++It)
    {
        const auto& Piece = It->GetPiece();
        if (Piece.Kind == Kind && (RuleId == 0 || Piece.RuleId == RuleId))
        {
            return *It;
        }
    }
    return nullptr;
}

AEmpireGrayboxPiece* FindWood(UWorld& World)
{
    for (TActorIterator<AEmpireGrayboxPiece> It(&World); It; ++It)
    {
        const auto& Piece = It->GetPiece();
        if (Piece.Kind == EEmpirePieceKind::Resource && Piece.Resource == EEmpireResourceKind::Wood && Piece.ResourceLeft > 0)
        {
            return *It;
        }
    }
    return nullptr;
}

void IssueSmokeOrder(AEmpireGrayboxController& Player, EEmpireWorldAction Action, int32 UnitId,
    AEmpireGrayboxPiece* Target = nullptr, EEmpireFacility Facility = EEmpireFacility::None)
{
    FEmpireWorldOrder Order;
    Order.Action = Action;
    Order.UnitIds.Add(UnitId);
    Order.Destination = SmokeMoveCell;
    Order.Target = Target;
    Order.Facility = Facility;
    Player.ServerIssueWorldOrder(Order);
}

bool ExitSmoke(uint8 Code)
{
    GLog->Flush();
    FPlatformMisc::RequestExitWithStatus(false, Code, TEXT("EmpireDota packaged smoke"));
    return false;
}
}
#endif

bool UEmpirePackagedSmokeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
    return false;
#else
    FString RequestedScenario;
    return Super::ShouldCreateSubsystem(Outer) && FPlatformProperties::RequiresCookedData() &&
        FParse::Param(FCommandLine::Get(), TEXT("NullRHI")) &&
        FParse::Value(FCommandLine::Get(), TEXT("EmpirePackagedSmoke="), RequestedScenario);
#endif
}

#if !UE_BUILD_SHIPPING
void UEmpirePackagedSmokeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    const TCHAR* CommandLine = FCommandLine::Get();
    FString Scenario, Role;
    FParse::Value(CommandLine, TEXT("EmpirePackagedSmoke="), Scenario);
    FParse::Value(CommandLine, TEXT("EmpireSmokeRole="), Role);
    bHost = Role.Equals(TEXT("Host"), ESearchCase::IgnoreCase);
    bVictory = Scenario.Equals(TEXT("Victory"), ESearchCase::IgnoreCase);
    const bool bValidRole = bHost || Role.Equals(TEXT("Client"), ESearchCase::IgnoreCase);
    const bool bValidScenario = bVictory || Scenario.Equals(TEXT("Defeat"), ESearchCase::IgnoreCase);
    Tag = FString::Printf(TEXT("scenario=%s role=%s"),
        bValidScenario ? (bVictory ? TEXT("Victory") : TEXT("Defeat")) : TEXT("Invalid"),
        bValidRole ? (bHost ? TEXT("Host") : TEXT("Client")) : TEXT("Invalid"));
    if (!bValidRole || !bValidScenario)
    {
        Fail(TEXT("Expected -EmpirePackagedSmoke=Victory|Defeat and -EmpireSmokeRole=Host|Client"));
        return;
    }
    if (bHost && (!FParse::Value(CommandLine, TEXT("port="), ListenPort) || ListenPort <= 0 || ListenPort > 65535 ||
        !FParse::Value(CommandLine, TEXT("EmpireSmokeStopFile="), StopFile) || StopFile.IsEmpty() ||
        FPaths::IsRelative(StopFile) ||
        !FParse::Value(CommandLine, TEXT("EmpireSmokeRematchFile="), RematchFile) || RematchFile.IsEmpty() ||
        FPaths::IsRelative(RematchFile)))
    {
        Fail(TEXT("Host requires -port and absolute -EmpireSmokeStopFile and -EmpireSmokeRematchFile"));
        return;
    }

    UE_LOG(LogEmpirePackagedSmoke, Display, TEXT("EMPIRE_PACKAGED_SMOKE START %s"), *Tag);
    WaitFor(EStep::Lobby, TEXT("packaged network lobby"), 75.0);
    TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,
        &UEmpirePackagedSmokeSubsystem::Tick));
}

void UEmpirePackagedSmokeSubsystem::Deinitialize()
{
    if (TickHandle.IsValid())
    {
        FTSTicker::RemoveTicker(TickHandle);
        TickHandle.Reset();
    }
    Super::Deinitialize();
}

bool UEmpirePackagedSmokeSubsystem::WaitFor(EStep Next, const TCHAR* Description, double Seconds)
{
    Step = Next;
    StepName = Description;
    Deadline = FPlatformTime::Seconds() + Seconds;
    UE_LOG(LogEmpirePackagedSmoke, Display, TEXT("EMPIRE_PACKAGED_SMOKE STEP %s waiting=%s"), *Tag, StepName);
    return true;
}

bool UEmpirePackagedSmokeSubsystem::Fail(const FString& Reason)
{
    UE_LOG(LogEmpirePackagedSmoke, Error, TEXT("EMPIRE_PACKAGED_SMOKE FAIL %s waiting=%s: %s"),
        *Tag, StepName, *Reason);
    return ExitSmoke(1);
}

bool UEmpirePackagedSmokeSubsystem::Tick(float)
{
    auto* World = GetGameInstance()->GetWorld();
    const auto* State = World ? World->GetGameState<AEmpireGameState>() : nullptr;
    if (FPlatformTime::Seconds() > Deadline)
    {
        return Fail(FString::Printf(TEXT("wall-clock timeout (net mode %d, phase %s, match second %d, %d seats)"),
            World ? static_cast<int32>(World->GetNetMode()) : -1,
            State ? *UEnum::GetValueAsString(State->Snapshot.Phase) : TEXT("no game state"),
            State ? State->Snapshot.ElapsedSeconds : -1, State ? State->Snapshot.Players.Num() : 0));
    }
    if (Step == EStep::Release)
    {
        return FPaths::FileExists(StopFile) ? ExitSmoke(0) : true;
    }

    // A joining game can briefly have a different world before travel and replication finish.
    if (!World || !World->HasBegunPlay() || World->GetNetMode() != (bHost ? NM_ListenServer : NM_Client) || !State)
    {
        return true;
    }
    auto* Player = Cast<AEmpireGrayboxController>(GetGameInstance()->GetFirstLocalPlayerController(World));
    if (!Player || !Player->IsLocalController() || Player->HasAuthority() != bHost || Player->GetMatchPlayerId() <= 0)
    {
        return true;
    }
    const int32 PlayerId = Player->GetMatchPlayerId();
    const auto& View = State->Snapshot;
    const auto* Seat = View.Players.FindByPredicate([PlayerId](const FEmpirePlayerView& Entry)
        { return Entry.PlayerId == PlayerId && Entry.bConnected; });
    if (!Seat)
    {
        return true;
    }
    if (View.RequiredPlayers != 2)
    {
        return Fail(FString::Printf(TEXT("Expected a two-seat lobby, got %d"), View.RequiredPlayers));
    }
    if (Step == EStep::Rematch)
    {
        return VerifyRematch(*World, *Player, View);
    }
    if (View.Phase == EEmpireMatchPhase::Victory || View.Phase == EEmpireMatchPhase::Defeat)
    {
        if (Step != EStep::Outcome || View.Phase != (bVictory ? EEmpireMatchPhase::Victory : EEmpireMatchPhase::Defeat))
        {
            return Fail(FString::Printf(TEXT("Unexpected %s at match second %d"),
                *UEnum::GetValueAsString(View.Phase), View.ElapsedSeconds));
        }
    }

    const auto Facility = bHost ? EEmpireFacility::ArcheryRange : EEmpireFacility::Barracks;
    const auto Troop = bHost ? EEmpireUnitType::Archer : EEmpireUnitType::Swordsman;
    switch (Step)
    {
    case EStep::Lobby:
    {
        if (View.Phase != EEmpireMatchPhase::Lobby)
        {
            return Fail(TEXT("Expected a fresh lobby"));
        }
        if (bHost)
        {
            auto* Driver = World->GetNetDriver();
            const auto* Mode = World->GetAuthGameMode<AEmpireGrayboxGameMode>();
            if (!Mode || Mode->UsesFiveSeatScenario() || !Driver || !Driver->IsNetResourceValid())
            {
                return Fail(TEXT("Expected a networked Rapid listen host"));
            }
            const FString Address = Driver->LowLevelGetNetworkNumber();
            if (!Address.EndsWith(FString::Printf(TEXT(":%d"), ListenPort)))
            {
                return Fail(FString::Printf(TEXT("Requested UDP port %d, but the game bound '%s'"), ListenPort, *Address));
            }
            UE_LOG(LogEmpirePackagedSmoke, Display, TEXT("EMPIRE_PACKAGED_SMOKE LISTENING %s port=%d"),
                *Tag, ListenPort);
        }
        FEmpireCommand Command;
        Command.Kind = EEmpireCommandKind::ChooseLoadout;
        Command.Seat = Facility;
        Command.Troop = Troop;
        Player->ServerSubmitCommand(Command);
        return WaitFor(EStep::Loadout, TEXT("applied ChooseLoadout"));
    }
    case EStep::Loadout:
        if (Seat->Seat == Facility && Seat->Troop == Troop)
        {
            FEmpireCommand Command;
            Command.Kind = EEmpireCommandKind::SetReady;
            Command.bReady = true;
            Player->ServerSubmitCommand(Command);
            return WaitFor(EStep::Match, TEXT("both seats ready and match started"), 60.0);
        }
        return true;

    case EStep::Match:
        if (View.Phase != EEmpireMatchPhase::InProgress)
        {
            return true;
        }
        if (View.Players.Num() != 2 || View.Players.ContainsByPredicate([](const FEmpirePlayerView& Entry)
            { return !Entry.bReady || !Entry.bConnected; }))
        {
            return Fail(TEXT("The match did not start with two connected and ready seats"));
        }
        if (bHost)
        {
            // Advance the same rule clock, movement and combat at a higher rate in this test process.
            World->GetWorldSettings()->SetTimeDilation(bVictory ? 4.0f : 8.0f);
        }
        return bVictory && !bHost ? WaitFor(EStep::Farmer, TEXT("replicated local farmer")) :
            WaitFor(EStep::Outcome, bVictory ? TEXT("winning siege by the remote seat") : TEXT("idle raid defeat"), 100.0);

    case EStep::Outcome:
        return ObserveOutcome(*World, *State, PlayerId);

    default:
        return DriveSiege(*World, *Player, View, *Seat);
    }
}

bool UEmpirePackagedSmokeSubsystem::DriveSiege(UWorld& World, AEmpireGrayboxController& Player,
    const FEmpireMatchSnapshot& View, const FEmpirePlayerView& Seat)
{
    using enum EEmpirePieceKind;
    switch (Step)
    {
    case EStep::Farmer:
        if (const auto* Body = Seat.FarmerId > 0 ? FindSmokePiece(World, FriendlyUnit, Seat.FarmerId) : nullptr;
            Body && Body->GetPiece().PlayerId == Seat.PlayerId && Body->GetPiece().Unit == EEmpireUnitType::Farmer)
        {
            if (auto* Wood = FindWood(World))
            {
                IssueSmokeOrder(Player, EEmpireWorldAction::Gather, Seat.FarmerId, Wood);
                return WaitFor(EStep::Delivery, TEXT("wood physically delivered and credited to the remote seat"));
            }
        }
        return true;

    case EStep::Delivery:
    {
        const auto* State = World.GetGameState<AEmpireGameState>();
        const auto* Round = State ? State->GetRoundStats() : nullptr;
        const auto* Stats = Round ? Round->FindSeat(Seat.PlayerId) : nullptr;
        if (Stats && Stats->Delivered.Wood > 0)
        {
            IssueSmokeOrder(Player, EEmpireWorldAction::Move, Seat.FarmerId);
            return WaitFor(EStep::Move, TEXT("farmer moving to the requested cell"));
        }
        return true;
    }

    case EStep::Move:
        if (const auto* Body = Seat.FarmerId > 0 ? FindSmokePiece(World, FriendlyUnit, Seat.FarmerId) : nullptr;
            Body && FVector::Dist2D(Body->GetActorLocation(), EmpireGraybox::ToWorld(SmokeMoveCell)) < 55.0)
        {
            for (TActorIterator<AEmpireGrayboxPiece> It(&World); It; ++It)
            {
                if (It->GetPiece().Kind == Plot && EmpireGraybox::ToCell(It->GetActorLocation()) == SmokePlotCell)
                {
                    IssueSmokeOrder(Player, EEmpireWorldAction::Construct, Seat.FarmerId, *It, EEmpireFacility::Barracks);
                    return WaitFor(EStep::BuildStart, TEXT("remote farmer starts barracks at the chosen plot"));
                }
            }
        }
        return true;

    case EStep::BuildStart:
    {
        const auto* Building = View.Buildings.FindByPredicate([&Seat](const FEmpireBuildingView& Entry)
            { return Entry.Type == EEmpireFacility::Barracks && Entry.BuilderId == Seat.FarmerId &&
                Entry.ConstructionSeconds > 0; });
        const auto* Site = Building ? FindSmokePiece(World, Facility, Building->BuildingId) : nullptr;
        if (Site && Site->GetPiece().bConstructing &&
            EmpireGraybox::ToCell(Site->GetActorLocation()) == SmokePlotCell)
        {
            // The rule snapshot clears BuilderId when the job finishes. Follow the site ID from now on.
            BuildingId = Building->BuildingId;
            return WaitFor(EStep::Build, TEXT("barracks finishes at the chosen plot"));
        }
        return true;
    }
    case EStep::Build:
    {
        const auto* Building = View.Buildings.FindByPredicate([this](const FEmpireBuildingView& Entry)
            { return Entry.BuildingId == BuildingId; });
        const auto* Site = Building ? FindSmokePiece(World, Facility, BuildingId) : nullptr;
        if (Site && !Site->GetPiece().bConstructing && Building->ConstructionSeconds == 0)
        {
            FEmpireCommand Command;
            Command.Kind = EEmpireCommandKind::Train;
            Command.BuildingId = BuildingId;
            Command.Troop = EEmpireUnitType::Swordsman;
            Player.ServerSubmitCommand(Command);
            return WaitFor(EStep::Train, TEXT("trained swordsman from that barracks"));
        }
        return true;
    }
    case EStep::Train:
    {
        const auto* Unit = View.Units.FindByPredicate([this, &Seat](const FEmpireUnitView& Entry)
        {
            return Entry.OwnerId == Seat.PlayerId && Entry.Type == EEmpireUnitType::Swordsman &&
                Entry.SpawnBuildingId == BuildingId;
        });
        const auto* Soldier = Unit ? FindSmokePiece(World, FriendlyUnit, Unit->UnitId) : nullptr;
        auto* Tower = FindSmokePiece(World, Outpost);
        if (Soldier && Soldier->GetPiece().PlayerId == Seat.PlayerId && Tower)
        {
            SoldierId = Unit->UnitId;
            IssueSmokeOrder(Player, EEmpireWorldAction::Attack, SoldierId, Tower);
            return WaitFor(EStep::Outpost, TEXT("outpost destroyed by the swordsman"));
        }
        return true;
    }
    case EStep::Outpost:
        if (!View.Units.ContainsByPredicate([this](const FEmpireUnitView& Unit) { return Unit.UnitId == SoldierId; }))
        {
            return Fail(TEXT("The siege lost its trained swordsman"));
        }
        if (!FindSmokePiece(World, Outpost))
        {
            if (auto* Base = FindSmokePiece(World, EnemyBase))
            {
                IssueSmokeOrder(Player, EEmpireWorldAction::Attack, SoldierId, Base);
                return WaitFor(EStep::Outcome, TEXT("enemy base destroyed and Victory replicated"));
            }
        }
        return true;

    default:
        return Fail(TEXT("Unexpected siege step"));
    }
}

bool UEmpirePackagedSmokeSubsystem::ObserveOutcome(UWorld& World, const AEmpireGameState& State, int32 PlayerId)
{
    const auto& View = State.Snapshot;
    const auto* Base = FindSmokePiece(World, bVictory ? EEmpirePieceKind::EnemyBase : EEmpirePieceKind::FriendlyBase);
    if (!Base)
    {
        return true;
    }
    const auto& Piece = Base->GetPiece();
    bSawBaseDamage |= View.Phase == EEmpireMatchPhase::InProgress && Piece.Health > 0 && Piece.Health < Piece.MaxHealth;
    if (View.Phase != (bVictory ? EEmpireMatchPhase::Victory : EEmpireMatchPhase::Defeat) || Piece.Health != 0)
    {
        return true; // Piece health and the match snapshot arrive on separate actor channels.
    }
    if (!bSawBaseDamage)
    {
        return Fail(TEXT("No nonlethal damage observed before the terminal phase"));
    }
    if (bVictory)
    {
        const auto* SwordsmanSeat = View.Players.FindByPredicate([](const FEmpirePlayerView& Seat)
            { return Seat.Troop == EEmpireUnitType::Swordsman; });
        const auto* Round = State.GetRoundStats();
        const auto* Stats = Round && SwordsmanSeat ? Round->FindSeat(SwordsmanSeat->PlayerId) : nullptr;
        if (!Stats || Stats->Delivered.Wood <= 0 || Stats->MilitaryProduced == 0)
        {
            return true; // Wait for the round report as well as the objective.
        }
        if (Stats->MilitaryProduced != 1 || Stats->FirstMilitarySecond < 0 ||
            Stats->FirstMilitarySecond > View.ElapsedSeconds)
        {
            return Fail(TEXT("Victory report did not record the one trained swordsman"));
        }
    }
    else
    {
        const auto* Warning = State.FindTeamSignal(EEmpireTeamSignalKind::RaidApproaching, 0);
        const auto* Hit = State.FindTeamSignal(EEmpireTeamSignalKind::MainBaseUnderAttack, 0);
        if (!Warning || !Hit)
        {
            return true;
        }
        if (Warning->ExpiresAtSecond != EmpireGraybox::RapidScenario.FirstRaidSecond ||
            Hit->PublishedSecond < Warning->ExpiresAtSecond ||
            View.Units.ContainsByPredicate([](const FEmpireUnitView& Unit) { return Unit.Type != EEmpireUnitType::Farmer; }) ||
            !View.Buildings.IsEmpty())
        {
            return Fail(TEXT("Defeat did not follow the idle Rapid raid path"));
        }
    }

    OutcomeRound = View.RoundNumber;
    OutcomePlayerId = PlayerId;
    UE_LOG(LogEmpirePackagedSmoke, Display, TEXT("EMPIRE_PACKAGED_SMOKE OUTCOME %s player=%d second=%d objective_hp=0"),
        *Tag, PlayerId, View.ElapsedSeconds);
    GLog->Flush();
    return WaitFor(EStep::Rematch, TEXT("both peers back in the same room"), 25.0);
}

bool UEmpirePackagedSmokeSubsystem::VerifyRematch(UWorld& World, AEmpireGrayboxController& Player,
    const FEmpireMatchSnapshot& View)
{
    if (bHost && !bRequestedRematch && FPaths::FileExists(RematchFile))
    {
        bRequestedRematch = true;
        Player.ServerReturnToRoom(OutcomeRound);
        return true;
    }
    if (View.RoundNumber == OutcomeRound)
    {
        return true;
    }
    if (View.RoundNumber != OutcomeRound + 1 || View.Phase != EEmpireMatchPhase::Lobby || View.ElapsedSeconds != 0 ||
        !View.Units.IsEmpty() || !View.Buildings.IsEmpty() || Player.GetMatchPlayerId() != OutcomePlayerId ||
        View.Players.Num() != 2 ||
        View.Players.ContainsByPredicate([](const FEmpirePlayerView& Seat)
        {
            return !Seat.bConnected || Seat.bReady || Seat.Seat != EEmpireFacility::None;
        }))
    {
        return Fail(TEXT("The next room round did not preserve the connected seats or reset the battle"));
    }
    const auto* State = World.GetGameState<AEmpireGameState>();
    const auto* Round = State ? State->GetRoundStats() : nullptr;
    if (!Round)
    {
        return true;
    }
    if (!Round->Seats.IsEmpty())
    {
        return Fail(TEXT("The next round retained statistics from the previous match"));
    }
    const auto* Home = FindSmokePiece(World, EEmpirePieceKind::FriendlyBase);
    const auto* Enemy = FindSmokePiece(World, EEmpirePieceKind::EnemyBase);
    if (!Home || !Enemy || Home->GetPiece().Health != Home->GetPiece().MaxHealth ||
        Enemy->GetPiece().Health != Enemy->GetPiece().MaxHealth)
    {
        return true; // Fresh board actors are replicated separately.
    }
    UE_LOG(LogEmpirePackagedSmoke, Display, TEXT("EMPIRE_PACKAGED_SMOKE PASS %s player=%d reset_round=%d"),
        *Tag, OutcomePlayerId, View.RoundNumber);
    GLog->Flush();
    return bHost ? WaitFor(EStep::Release, TEXT("runner confirming client completion"), 25.0) : ExitSmoke(0);
}
#endif
