#include "Rules/MatchRules.h"

#include "RulesCatalog.h"

#include <algorithm>
#include <numeric>

namespace empire::rules
{
namespace
{
void Add(Resources& total, const Resources& amount)
{
    total.Food += amount.Food;
    total.Wood += amount.Wood;
    total.Gold += amount.Gold;
}
}

std::int32_t UnitBonuses::ApplyAttackDamage(std::int32_t baseDamage, bool mountedTarget) const
{
    return baseDamage + AttackDamage + (mountedTarget ? MountedDamage : 0);
}

double UnitBonuses::ApplyMoveSpeed(double baseSpeed) const
{
    return baseSpeed * (1.0 + MoveSpeedPercent / 100.0);
}

std::int32_t UnitBonuses::ApplyArmor(std::int32_t damage) const
{
    return damage > 0 ? std::max(1, damage - Armor) : 0;
}

std::int32_t UnitBonuses::RedirectedDamage(std::int32_t damage, std::int32_t baseCap) const
{
    if (damage < 2)
    {
        return 0;
    }
    // Shield Wall adds damage to the normal capped share, but cannot absorb the entire hit.
    return std::min(damage - 1, std::min(baseCap, damage / 2) + EscortShare);
}

MatchRules::MatchRules(std::int32_t requiredPlayers)
    : RequiredPlayers(std::clamp(requiredPlayers, std::int32_t{1}, MaxPlayers))
{
}

PlayerId MatchRules::Connect()
{
    if (CurrentPhase != Phase::Lobby || Players.size() >= static_cast<std::size_t>(RequiredPlayers))
    {
        return 0;
    }

    const auto id = NextPlayer++;
    Players.try_emplace(id);
    return id;
}

bool MatchRules::Disconnect(PlayerId player, bool reserveLobbySeat)
{
    const auto found = Players.find(player);
    if (found == Players.end() || !found->second.Connected)
    {
        return false;
    }

    if (CurrentPhase == Phase::Lobby && !reserveLobbySeat)
    {
        Players.erase(found);
    }
    else
    {
        found->second.Connected = false;
        if (CurrentPhase == Phase::Lobby)
        {
            found->second.Ready = false;
        }
    }
    return true;
}

bool MatchRules::Reconnect(PlayerId player)
{
    const auto found = Players.find(player);
    if (found == Players.end() || found->second.Connected)
    {
        return false;
    }
    found->second.Connected = true;
    return true;
}

bool MatchRules::ReleaseLobbyReservations()
{
    return CurrentPhase == Phase::Lobby &&
        std::erase_if(Players, [](const auto& entry) { return !entry.second.Connected; }) > 0;
}

bool MatchRules::ResetRound()
{
    if (CurrentPhase != Phase::Victory && CurrentPhase != Phase::Defeat)
    {
        return false;
    }

    // Keep both ID allocators and connected seat identities for the life of this room.
    std::erase_if(Players, [](const auto& entry) { return !entry.second.Connected; });
    for (auto& entry : Players)
    {
        entry.second = PlayerState{};
    }
    Units.clear();
    Buildings.clear();
    TeamResearch.clear();
    Stockpile = {};
    ElapsedSeconds = 0;
    CurrentPhase = Phase::Lobby;
    return true;
}

Decision MatchRules::ChooseLoadout(PlayerId player, Facility seat)
{
    if (CurrentPhase != Phase::Lobby)
    {
        return Decision::WrongPhase;
    }
    const auto found = Players.find(player);
    if (found == Players.end() || !found->second.Connected)
    {
        return Decision::PlayerUnavailable;
    }
    if (!catalog::Find(catalog::Facilities, seat) || catalog::TrainingSlotCount(seat) == 0)
    {
        return Decision::InvalidLoadout;
    }

    for (const auto& [id, state] : Players)
    {
        if (id != player && state.Seat == seat)
        {
            return Decision::SeatTaken;
        }
    }

    auto& state = found->second;
    if (state.Seat != seat)
    {
        state.Seat = seat;
        state.Ready = false;
    }
    return Decision::Accepted;
}

Decision MatchRules::ChooseNation(PlayerId player, Nation nation)
{
    if (CurrentPhase != Phase::Lobby)
    {
        return Decision::WrongPhase;
    }
    const auto found = Players.find(player);
    if (found == Players.end() || !found->second.Connected)
    {
        return Decision::PlayerUnavailable;
    }
    if (nation == Nation::None || static_cast<std::uint8_t>(nation) > static_cast<std::uint8_t>(Nation::Saracen))
    {
        return Decision::InvalidLoadout;
    }

    auto& state = found->second;
    if (state.Nation != nation)
    {
        state.Nation = nation;
        // Changing look mid-lobby should not keep a stale ready flag.
        state.Ready = false;
    }
    return Decision::Accepted;
}

Decision MatchRules::SetReady(PlayerId player, bool ready)
{
    if (CurrentPhase != Phase::Lobby)
    {
        return Decision::WrongPhase;
    }
    const auto found = Players.find(player);
    if (found == Players.end() || !found->second.Connected)
    {
        return Decision::PlayerUnavailable;
    }
    if (ready && found->second.Seat == Facility::None)
    {
        return Decision::InvalidLoadout;
    }

    found->second.Ready = ready;
    StartIfReady();
    return Decision::Accepted;
}

void MatchRules::StartIfReady()
{
    if (Players.size() != static_cast<std::size_t>(RequiredPlayers) ||
        !std::all_of(Players.begin(), Players.end(), [](const auto& entry)
            { return entry.second.Connected && entry.second.Ready; }))
    {
        return;
    }

    Stockpile = catalog::StartingStockpile;
    Buildings.emplace(NextEntity++, BuildingState{Facility::MainBase, 0, 0, {}, {}});
    for (auto& [id, player] : Players)
    {
        player.Farmer = SpawnUnit(id, UnitType::Farmer);
    }
    CurrentPhase = Phase::InProgress;
}

Decision MatchRules::CheckActivePlayer(PlayerId player) const
{
    if (CurrentPhase != Phase::InProgress)
    {
        return Decision::WrongPhase;
    }
    const auto found = Players.find(player);
    return found != Players.end() && found->second.Connected
        ? Decision::Accepted : Decision::PlayerUnavailable;
}

ConstructionOrder MatchRules::BeginConstruction(PlayerId player, EntityId farmer, Facility facility)
{
    if (const auto status = CheckActivePlayer(player); status != Decision::Accepted)
    {
        return {status};
    }
    return BeginOrderedConstruction(player, farmer, facility);
}

ConstructionOrder MatchRules::BeginOrderedConstruction(PlayerId owner, EntityId farmer, Facility facility)
{
    if (CurrentPhase != Phase::InProgress)
    {
        return {Decision::WrongPhase};
    }
    const auto player = Players.find(owner);
    if (player == Players.end() || farmer == 0 || player->second.Farmer != farmer)
    {
        return {Decision::NotOwned};
    }
    const auto* definition = catalog::Find(catalog::Facilities, facility);
    if (!definition)
    {
        return {Decision::InvalidTarget};
    }
    if (std::any_of(Buildings.begin(), Buildings.end(), [farmer](const auto& entry)
        { return entry.second.Builder == farmer; }))
    {
        return {Decision::Busy};
    }

    auto seatOwner = std::find_if(Players.begin(), Players.end(), [facility](const auto& entry)
        { return entry.second.Seat == facility; });
    const bool useReserve = seatOwner != Players.end() && !seatOwner->second.StarterBuildingSpent;
    if (!useReserve && !Spend(definition->Cost))
    {
        return {Decision::InsufficientResources};
    }

    const auto id = NextEntity++;
    Buildings.emplace(id, BuildingState{facility, farmer, definition->Seconds, {}, {}});
    if (useReserve)
    {
        seatOwner->second.StarterBuildingSpent = true;
    }
    return {Decision::Accepted, id};
}

Decision MatchRules::Train(PlayerId player, EntityId building, UnitType troop)
{
    if (const auto status = CheckActivePlayer(player); status != Decision::Accepted)
    {
        return status;
    }
    auto& owner = Players.at(player);
    const auto* definition = catalog::Find(catalog::Troops, troop);
    if (!definition || owner.Seat != definition->FacilityType)
    {
        return Decision::InvalidLoadout;
    }
    const auto slot = catalog::TrainingSlotFor(definition->FacilityType, troop);
    if (slot < 0 || slot >= static_cast<int>(MaxTrainingSlots))
    {
        return Decision::InvalidLoadout;
    }
    const auto found = Buildings.find(building);
    if (found == Buildings.end() || found->second.Type != definition->FacilityType ||
        found->second.ConstructionSeconds != 0)
    {
        return Decision::InvalidTarget;
    }

    auto& facility = found->second;
    if (facility.Training[slot])
    {
        return Decision::Busy;
    }
    if (PopulationUsed(player) >= catalog::PopulationLimit)
    {
        return Decision::PopulationLimit;
    }
    if (owner.StarterTroopSpent && !Spend(definition->Cost))
    {
        return Decision::InsufficientResources;
    }

    owner.StarterTroopSpent = true;
    facility.Training[slot] = TrainingJob{player, troop, definition->Seconds};
    return Decision::Accepted;
}

Decision MatchRules::Research(PlayerId player, EntityId building, Technology upgrade)
{
    if (const auto status = CheckActivePlayer(player); status != Decision::Accepted)
    {
        return status;
    }
    const auto* definition = catalog::Find(catalog::Technologies, upgrade);
    const auto found = Buildings.find(building);
    if (!definition || found == Buildings.end() || found->second.Type != definition->FacilityType ||
        found->second.ConstructionSeconds != 0)
    {
        return Decision::InvalidTarget;
    }

    const auto& owner = Players.at(player);
    const bool teamWide = definition->RequiredTroop == UnitType::None;
    if (!teamWide && !catalog::SeatTrains(owner.Seat, definition->RequiredTroop))
    {
        return Decision::InvalidLoadout;
    }
    const auto& completed = teamWide ? TeamResearch : owner.Research;
    if (completed.contains(upgrade))
    {
        return Decision::AlreadyResearched;
    }
    for (const auto& entry : Buildings)
    {
        const auto& job = entry.second.Research;
        if (job && job->Upgrade == upgrade && (teamWide || job->Owner == player))
        {
            return Decision::ResearchInProgress;
        }
    }

    auto& facility = found->second;
    if (facility.Research)
    {
        return Decision::Busy;
    }
    if (!Spend(definition->Cost))
    {
        return Decision::InsufficientResources;
    }

    facility.Research = ResearchJob{player, upgrade, definition->Seconds};
    return Decision::Accepted;
}

bool MatchRules::CanCommand(PlayerId player, EntityId unit) const
{
    const auto found = Units.find(unit);
    return CheckActivePlayer(player) == Decision::Accepted &&
        found != Units.end() && found->second.Owner == player;
}

bool MatchRules::DeliverToMainBase(const Resources& cargo)
{
    constexpr auto Limit = catalog::StockpileLimit;
    if (CurrentPhase != Phase::InProgress || cargo == Resources{} ||
        cargo.Food < 0 || cargo.Food > Limit - Stockpile.Food ||
        cargo.Wood < 0 || cargo.Wood > Limit - Stockpile.Wood ||
        cargo.Gold < 0 || cargo.Gold > Limit - Stockpile.Gold)
    {
        return false;
    }
    Add(Stockpile, cargo);
    return true;
}

bool MatchRules::Spend(const Resources& cost)
{
    if (Stockpile.Food < cost.Food || Stockpile.Wood < cost.Wood || Stockpile.Gold < cost.Gold)
    {
        return false;
    }
    Stockpile.Food -= cost.Food;
    Stockpile.Wood -= cost.Wood;
    Stockpile.Gold -= cost.Gold;
    return true;
}

EntityId MatchRules::SpawnUnit(PlayerId player, UnitType type, EntityId spawnBuilding)
{
    const auto id = NextEntity++;
    Units.emplace(id, UnitState{player, type, spawnBuilding});
    return id;
}

bool MatchRules::ReportUnitDied(EntityId unit)
{
    const auto found = Units.find(unit);
    if (CurrentPhase != Phase::InProgress || found == Units.end())
    {
        return false;
    }
    if (found->second.Type == UnitType::Farmer)
    {
        auto& owner = Players.at(found->second.Owner);
        owner.Farmer = 0;
        owner.RespawnSeconds = catalog::RespawnSeconds;
        std::erase_if(Buildings, [unit](const auto& entry) { return entry.second.Builder == unit; });
    }
    Units.erase(found);
    return true;
}

bool MatchRules::ReportFriendlyBuildingDestroyed(EntityId building)
{
    const auto found = Buildings.find(building);
    if (CurrentPhase != Phase::InProgress || found == Buildings.end())
    {
        return false;
    }
    if (found->second.Type == Facility::MainBase)
    {
        CurrentPhase = Phase::Defeat;
    }
    Buildings.erase(found);
    return true;
}

bool MatchRules::ReportEnemyBaseDestroyed()
{
    if (CurrentPhase != Phase::InProgress)
    {
        return false;
    }
    CurrentPhase = Phase::Victory;
    return true;
}

bool MatchRules::AdvanceOneSecond()
{
    if (CurrentPhase != Phase::InProgress)
    {
        return false;
    }
    ++ElapsedSeconds;
    for (auto& [id, player] : Players)
    {
        if (player.RespawnSeconds > 0 && --player.RespawnSeconds == 0)
        {
            player.Farmer = SpawnUnit(id, UnitType::Farmer);
        }
    }

    for (auto& entry : Buildings)
    {
        auto& building = entry.second;
        if (building.ConstructionSeconds > 0)
        {
            if (--building.ConstructionSeconds == 0)
            {
                building.Builder = 0;
            }
            continue;
        }
        for (auto& job : building.Training)
        {
            if (job && --job->Seconds == 0)
            {
                SpawnUnit(job->Owner, job->Type, entry.first);
                job.reset();
            }
        }
        if (building.Research && --building.Research->Seconds == 0)
        {
            const auto& job = *building.Research;
            const auto* definition = catalog::Find(catalog::Technologies, job.Upgrade);
            auto& completed = definition->RequiredTroop == UnitType::None
                ? TeamResearch : Players.at(job.Owner).Research;
            completed.insert(job.Upgrade);
            building.Research.reset();
        }
    }
    return true;
}

Resources MatchRules::GetStarterReserve() const
{
    Resources total;
    if (CurrentPhase == Phase::Lobby)
    {
        return total;
    }
    for (const auto& entry : Players)
    {
        const auto& player = entry.second;
        if (!player.StarterBuildingSpent)
        {
            if (const auto* facility = catalog::Find(catalog::Facilities, player.Seat))
            {
                Add(total, facility->Cost);
            }
        }
        if (!player.StarterTroopSpent)
        {
            Add(total, catalog::StarterTroopCost(player.Seat));
        }
    }
    return total;
}

std::int32_t MatchRules::PopulationUsed(PlayerId player) const
{
    auto count = std::count_if(Units.begin(), Units.end(), [player](const auto& entry)
        { return entry.second.Owner == player && entry.second.Type != UnitType::Farmer; });
    count += std::accumulate(Buildings.begin(), Buildings.end(), std::ptrdiff_t{0},
        [player](std::ptrdiff_t total, const auto& entry)
        {
            return total + std::count_if(entry.second.Training.begin(), entry.second.Training.end(),
                [player](const auto& job) { return job && job->Owner == player; });
        });
    return static_cast<std::int32_t>(count);
}

std::int32_t MatchRules::FarmerCarryCapacity() const
{
    constexpr auto* upgrade = catalog::ResearchFor(Facility::MainBase, UnitType::None);
    return catalog::BaseCarryCapacity +
        (TeamResearch.contains(upgrade->Type) ? upgrade->CarryBonus : 0);
}

UnitBonuses MatchRules::GetUnitBonuses(EntityId unit) const
{
    const auto found = Units.find(unit);
    if (found == Units.end())
    {
        return {};
    }
    const auto* troop = catalog::Find(catalog::Troops, found->second.Type);
    const auto* upgrade = troop ? catalog::ResearchFor(troop->FacilityType, troop->Type) : nullptr;
    return upgrade && Players.at(found->second.Owner).Research.contains(upgrade->Type)
        ? upgrade->Bonuses : UnitBonuses{};
}

std::int32_t MatchRules::UnitArmorBonus(EntityId unit) const
{
    return GetUnitBonuses(unit).Armor;
}
}
