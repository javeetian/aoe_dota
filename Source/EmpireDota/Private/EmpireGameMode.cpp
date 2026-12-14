#include "EmpireGameMode.h"

#include "EmpireGameState.h"
#include "EmpirePlayerController.h"
#include "GameFramework/GameSession.h"
#include "HAL/PlatformTime.h"

namespace RulesCore = empire::rules;

namespace
{
#define EMPIRE_MATCH_VALUE(Wire, Core, Value) \
    static_assert(static_cast<uint8>(Wire::Value) == static_cast<uint8>(RulesCore::Core::Value))
EMPIRE_MATCH_VALUE(EEmpireFacility, Facility, None);
EMPIRE_MATCH_VALUE(EEmpireFacility, Facility, MainBase);
EMPIRE_MATCH_VALUE(EEmpireFacility, Facility, Barracks);
EMPIRE_MATCH_VALUE(EEmpireFacility, Facility, ArcheryRange);
EMPIRE_MATCH_VALUE(EEmpireFacility, Facility, Stable);
EMPIRE_MATCH_VALUE(EEmpireFacility, Facility, Workshop);
EMPIRE_MATCH_VALUE(EEmpireFacility, Facility, Castle);
EMPIRE_MATCH_VALUE(EEmpireUnitType, UnitType, None);
EMPIRE_MATCH_VALUE(EEmpireUnitType, UnitType, Farmer);
EMPIRE_MATCH_VALUE(EEmpireUnitType, UnitType, Swordsman);
EMPIRE_MATCH_VALUE(EEmpireUnitType, UnitType, Spearman);
EMPIRE_MATCH_VALUE(EEmpireUnitType, UnitType, Archer);
EMPIRE_MATCH_VALUE(EEmpireUnitType, UnitType, Knight);
EMPIRE_MATCH_VALUE(EEmpireUnitType, UnitType, Ram);
EMPIRE_MATCH_VALUE(EEmpireUnitType, UnitType, Guard);
EMPIRE_MATCH_VALUE(EEmpireTechnology, Technology, None);
EMPIRE_MATCH_VALUE(EEmpireTechnology, Technology, CarryCapacity);
EMPIRE_MATCH_VALUE(EEmpireTechnology, Technology, SwordArmor);
EMPIRE_MATCH_VALUE(EEmpireTechnology, Technology, SpearMountedDamage);
EMPIRE_MATCH_VALUE(EEmpireTechnology, Technology, ArcherDamage);
EMPIRE_MATCH_VALUE(EEmpireTechnology, Technology, KnightSpeed);
EMPIRE_MATCH_VALUE(EEmpireTechnology, Technology, RamArmor);
EMPIRE_MATCH_VALUE(EEmpireTechnology, Technology, GuardEscort);
EMPIRE_MATCH_VALUE(EEmpireMatchPhase, Phase, Lobby);
EMPIRE_MATCH_VALUE(EEmpireMatchPhase, Phase, InProgress);
EMPIRE_MATCH_VALUE(EEmpireMatchPhase, Phase, Victory);
EMPIRE_MATCH_VALUE(EEmpireMatchPhase, Phase, Defeat);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, Accepted);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, InvalidCommand);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, WrongPhase);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, PlayerUnavailable);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, InvalidLoadout);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, SeatTaken);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, InvalidTarget);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, NotOwned);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, Busy);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, InsufficientResources);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, PopulationLimit);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, ResearchInProgress);
EMPIRE_MATCH_VALUE(EEmpireCommandResult, Decision, AlreadyResearched);
#undef EMPIRE_MATCH_VALUE

FEmpireResources MakeResourceView(const RulesCore::Resources& Resources)
{
    FEmpireResources View;
    View.Food = Resources.Food;
    View.Wood = Resources.Wood;
    View.Gold = Resources.Gold;
    return View;
}
}

AEmpireGameMode::AEmpireGameMode()
{
    GameStateClass = AEmpireGameState::StaticClass();
    PlayerControllerClass = AEmpirePlayerController::StaticClass();
    bStartPlayersAsSpectators = true;
}

void AEmpireGameMode::InitGame(const FString& MapName, const FString& Options, FString& Error)
{
    Super::InitGame(MapName, Options, Error);
    Rules = RulesCore::MatchRules{RequiredPlayers};
}

void AEmpireGameMode::InitGameState()
{
    Super::InitGameState();
    PublishSnapshot();
}

void AEmpireGameMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    if (auto* Player = Cast<AEmpirePlayerController>(NewPlayer); Player && !bFrontMenu)
    {
        if (bManagedRoom && !Player->IsLocalController())
        {
            if (bRoomClosed || PendingAdmissions.Num() >= RulesCore::MaxPlayers)
            {
                RejectRoomAdmission(*Player, bRoomClosed ? EEmpireRoomNotice::HostClosed : EEmpireRoomNotice::Unavailable);
                return;
            }
            PendingAdmissions.Add(Player, FPlatformTime::Seconds() + 10.0);
            if (!GetWorldTimerManager().IsTimerActive(AdmissionClock))
            {
                GetWorldTimerManager().SetTimer(AdmissionClock, this, &AEmpireGameMode::ExpirePendingAdmissions, 0.5f, true);
            }
            Player->ClientRequestRoomAdmission();
            return;
        }

        Player->MatchPlayerId = Rules.Connect();
        if (Player->MatchPlayerId == 0)
        {
            if (GameSession)
            {
                GameSession->KickPlayer(Player, FText::FromString(TEXT("The match is full or has already started.")));
            }
            return;
        }
        Player->ForceNetUpdate();
        PublishSnapshot();
    }
}

void AEmpireGameMode::Logout(AController* Exiting)
{
    if (auto* Player = Cast<AEmpirePlayerController>(Exiting))
    {
        PendingAdmissions.Remove(Player);
        const int32 Id = Player->MatchPlayerId;
        // The retiring controller must not become authorized again if its seat is reclaimed.
        Player->MatchPlayerId = 0;
        if (Rules.Disconnect(Id, bManagedRoom))
        {
            PublishSnapshot();
        }
    }
    Super::Logout(Exiting);
}

int32 AEmpireGameMode::FindPlayerId(const AEmpirePlayerController* Player) const
{
    return HasAuthority() && IsValid(Player) && Player->GetWorld() == GetWorld()
        ? Player->GetMatchPlayerId() : 0;
}

EEmpireCommandResult AEmpireGameMode::HandlePlayerCommand(
    const AEmpirePlayerController& Player, const FEmpireCommand& Command)
{
    const int32 PlayerId = FindPlayerId(&Player);
    if (PlayerId == 0)
    {
        return EEmpireCommandResult::PlayerUnavailable;
    }

    const auto Before = Rules.GetPhase();
    auto Decision = RulesCore::Decision::InvalidCommand;
    switch (Command.Kind)
    {
    case EEmpireCommandKind::ChooseLoadout:
        Decision = Rules.ChooseLoadout(PlayerId, static_cast<RulesCore::Facility>(Command.Seat));
        break;
    case EEmpireCommandKind::ChooseNation:
        Decision = Rules.ChooseNation(PlayerId, static_cast<RulesCore::Nation>(Command.Nation));
        break;
    case EEmpireCommandKind::SetReady:
        Decision = Rules.SetReady(PlayerId, Command.bReady);
        break;
    case EEmpireCommandKind::Train:
        Decision = Rules.Train(PlayerId, Command.BuildingId, static_cast<RulesCore::UnitType>(Command.Troop));
        break;
    case EEmpireCommandKind::Research:
        Decision = Rules.Research(PlayerId, Command.BuildingId, static_cast<RulesCore::Technology>(Command.Upgrade));
        break;
    default:
        break;
    }

    if (Decision == RulesCore::Decision::Accepted)
    {
        if (Before == RulesCore::Phase::Lobby && Rules.GetPhase() == RulesCore::Phase::InProgress)
        {
            GetWorldTimerManager().SetTimer(RuleClock, this, &AEmpireGameMode::OnRuleSecond, 1.0f, true);
        }
        PublishSnapshot();
    }
    return static_cast<EEmpireCommandResult>(Decision);
}

int32 AEmpireGameMode::BeginValidatedConstruction(AEmpirePlayerController* Player, int32 FarmerId,
    EEmpireFacility Facility, EEmpireCommandResult& Result)
{
    const int32 PlayerId = FindPlayerId(Player);
    if (PlayerId == 0)
    {
        Result = EEmpireCommandResult::PlayerUnavailable;
        return 0;
    }

    const auto Order = Rules.BeginConstruction(PlayerId, FarmerId, static_cast<RulesCore::Facility>(Facility));
    Result = static_cast<EEmpireCommandResult>(Order.Status);
    if (Order.Status == RulesCore::Decision::Accepted)
    {
        PublishSnapshot();
    }
    return Order.Building;
}

int32 AEmpireGameMode::BeginOrderedConstruction(int32 OwnerId, int32 FarmerId,
    EEmpireFacility Facility, EEmpireCommandResult& Result)
{
    const auto Order = Rules.BeginOrderedConstruction(OwnerId, FarmerId, static_cast<RulesCore::Facility>(Facility));
    Result = static_cast<EEmpireCommandResult>(Order.Status);
    if (Order.Status == RulesCore::Decision::Accepted)
    {
        PublishSnapshot();
    }
    return Order.Building;
}

AEmpirePlayerController* AEmpireGameMode::FindConnectedController(int32 PlayerId) const
{
    if (PlayerId != 0)
    {
        for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        {
            if (auto* Player = Cast<AEmpirePlayerController>(It->Get()); FindPlayerId(Player) == PlayerId)
            {
                return Player;
            }
        }
    }
    return nullptr;
}

bool AEmpireGameMode::CanCommandUnit(const AEmpirePlayerController* Player, int32 UnitId) const
{
    return Rules.CanCommand(FindPlayerId(Player), UnitId);
}

RulesCore::UnitBonuses AEmpireGameMode::GetUnitBonuses(int32 UnitId) const
{
    return HasAuthority() ? Rules.GetUnitBonuses(UnitId) : RulesCore::UnitBonuses{};
}

bool AEmpireGameMode::ReportResourceDelivered(const FEmpireResources& Cargo)
{
    if (!HasAuthority() || !Rules.DeliverToMainBase({Cargo.Food, Cargo.Wood, Cargo.Gold}))
    {
        return false;
    }
    PublishSnapshot();
    return true;
}

bool AEmpireGameMode::ReportUnitDied(int32 UnitId)
{
    if (!HasAuthority() || !Rules.ReportUnitDied(UnitId))
    {
        return false;
    }
    PublishSnapshot();
    return true;
}

bool AEmpireGameMode::ReportFriendlyBuildingDestroyed(int32 BuildingId)
{
    if (!HasAuthority() || !Rules.ReportFriendlyBuildingDestroyed(BuildingId))
    {
        return false;
    }
    PublishSnapshot();
    return true;
}

bool AEmpireGameMode::ReportEnemyBaseDestroyed()
{
    if (!HasAuthority() || !Rules.ReportEnemyBaseDestroyed())
    {
        return false;
    }
    PublishSnapshot();
    return true;
}

void AEmpireGameMode::OnRuleSecond()
{
    if (Rules.AdvanceOneSecond())
    {
        PublishSnapshot();
    }
    else
    {
        GetWorldTimerManager().ClearTimer(RuleClock);
    }
}

void AEmpireGameMode::PublishSnapshot()
{
    auto* State = GetGameState<AEmpireGameState>();
    if (!State)
    {
        return;
    }

    FEmpireMatchSnapshot Snapshot;
    Snapshot.Phase = static_cast<EEmpireMatchPhase>(Rules.GetPhase());
    Snapshot.RoundNumber = RoundNumber;
    Snapshot.bFrontMenu = bFrontMenu;
    Snapshot.RequiredPlayers = Rules.GetRequiredPlayers();
    Snapshot.ElapsedSeconds = Rules.GetElapsedSeconds();
    Snapshot.Available = MakeResourceView(Rules.GetAvailableResources());
    Snapshot.StarterReserve = MakeResourceView(Rules.GetStarterReserve());
    Snapshot.FarmerCarryCapacity = Rules.FarmerCarryCapacity();
    for (const auto Upgrade : Rules.GetTeamResearch())
    {
        Snapshot.CompletedTeamResearch.Add(static_cast<EEmpireTechnology>(Upgrade));
    }

    Snapshot.Players.Reserve(static_cast<int32>(Rules.GetPlayers().size()));
    for (const auto& [Id, Player] : Rules.GetPlayers())
    {
        auto& View = Snapshot.Players.AddDefaulted_GetRef();
        View.PlayerId = Id;
        View.Seat = static_cast<EEmpireFacility>(Player.Seat);
        View.Nation = static_cast<EEmpireNation>(Player.Nation);
        View.bReady = Player.Ready;
        View.bConnected = Player.Connected;
        View.bStarterBuildingSpent = Player.StarterBuildingSpent;
        View.bStarterTroopSpent = Player.StarterTroopSpent;
        View.FarmerId = Player.Farmer;
        View.FarmerRespawnSeconds = Player.RespawnSeconds;
        View.PopulationUsed = Rules.PopulationUsed(Id);
        for (const auto Upgrade : Player.Research)
        {
            View.CompletedResearch.Add(static_cast<EEmpireTechnology>(Upgrade));
        }
    }

    Snapshot.Buildings.Reserve(static_cast<int32>(Rules.GetBuildings().size()));
    for (const auto& [Id, Building] : Rules.GetBuildings())
    {
        auto& View = Snapshot.Buildings.AddDefaulted_GetRef();
        View.BuildingId = Id;
        View.Type = static_cast<EEmpireFacility>(Building.Type);
        View.BuilderId = Building.Builder;
        View.ConstructionSeconds = Building.ConstructionSeconds;
        for (const auto& Job : Building.Training)
        {
            if (Job)
            {
                auto& ViewJob = View.TrainingJobs.AddDefaulted_GetRef();
                ViewJob.Troop = static_cast<EEmpireUnitType>(Job->Type);
                ViewJob.Seconds = Job->Seconds;
            }
        }
        if (Building.Research)
        {
            View.Research = static_cast<EEmpireTechnology>(Building.Research->Upgrade);
            View.ResearchSeconds = Building.Research->Seconds;
        }
    }

    Snapshot.Units.Reserve(static_cast<int32>(Rules.GetUnits().size()));
    for (const auto& [Id, Unit] : Rules.GetUnits())
    {
        auto& View = Snapshot.Units.AddDefaulted_GetRef();
        View.UnitId = Id;
        View.OwnerId = Unit.Owner;
        View.Type = static_cast<EEmpireUnitType>(Unit.Type);
        View.ArmorBonus = Rules.UnitArmorBonus(Id);
        View.SpawnBuildingId = Unit.SpawnBuilding;
    }

    State->PublishFromAuthority(MoveTemp(Snapshot));
}
