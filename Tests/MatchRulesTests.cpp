#include "Rules/MatchRules.h"

#include "Rules/RulesCatalog.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

namespace
{
using namespace empire::rules;

void Require(bool condition, std::string_view reason)
{
    if (!condition)
    {
        std::cerr << reason << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void Advance(MatchRules& game, std::int32_t seconds)
{
    for (std::int32_t i = 0; i < seconds; ++i)
    {
        Require(game.AdvanceOneSecond(), "the active match should advance");
    }
}

struct FivePlayerMatch
{
    MatchRules Game;
    std::array<PlayerId, 5> Team{};
    const std::array<Facility, 5> Seats{
        Facility::Barracks, Facility::ArcheryRange, Facility::Stable, Facility::Workshop, Facility::Castle
    };
    const std::array<UnitType, 5> Troops;

    explicit FivePlayerMatch(UnitType infantry = UnitType::Swordsman)
        : Troops{infantry, UnitType::Archer, UnitType::Knight, UnitType::Ram, UnitType::Guard}
    {
        for (auto& player : Team)
        {
            player = Game.Connect();
            Require(player != 0, "could not join a standard five-player room");
        }
        StartRound();
    }

    void StartRound()
    {
        for (std::size_t i = 0; i < Team.size(); ++i)
        {
            Require(Game.ChooseLoadout(Team[i], Seats[i], Troops[i]) == Decision::Accepted, "slot rejected");
            Require(Game.SetReady(Team[i], true) == Decision::Accepted, "ready rejected");
            Require(Game.GetPhase() == (i + 1 == Team.size() ? Phase::InProgress : Phase::Lobby),
                "match must wait for all five");
        }
    }

    EntityId Farmer(std::size_t slot) const
    {
        return Game.GetPlayers().at(Team[slot]).Farmer;
    }

    EntityId Build(std::size_t builder, Facility facility)
    {
        const auto order = Game.BeginConstruction(Team[builder], Farmer(builder), facility);
        Require(order.Status == Decision::Accepted, "construction should be accepted");
        Advance(Game, Game.GetBuildings().at(order.Building).ConstructionSeconds);
        Require(Game.GetBuildings().at(order.Building).Builder == 0, "builder should be free after completion");
        return order.Building;
    }

    EntityId MainBase() const
    {
        for (const auto& [id, building] : Game.GetBuildings())
        {
            if (building.Type == Facility::MainBase)
            {
                return id;
            }
        }
        return 0;
    }
};

EntityId FindTroop(const MatchRules& game, PlayerId owner, UnitType type)
{
    for (auto it = game.GetUnits().rbegin(); it != game.GetUnits().rend(); ++it)
    {
        if (it->second.Owner == owner && it->second.Type == type)
        {
            return it->first;
        }
    }
    return 0;
}

void LobbyLocks()
{
    MatchRules game{2};
    const auto first = game.Connect();
    const auto second = game.Connect();
    Require(first > 0 && second > first && game.Connect() == 0, "prototype room limit");
    Require(game.SetReady(first, true) == Decision::InvalidLoadout, "ready without loadout");
    Require(game.ChooseLoadout(first, Facility::Barracks, UnitType::Knight) == Decision::InvalidLoadout,
        "mismatched facility and troop");
    Require(game.ChooseLoadout(first, Facility::Barracks, UnitType::Swordsman) == Decision::Accepted, "sword seat");
    Require(game.SetReady(first, true) == Decision::Accepted, "first ready");
    Require(game.ChooseLoadout(second, Facility::Barracks, UnitType::Spearman) == Decision::SeatTaken,
        "sword and spear share an exclusive seat");
    Require(game.ChooseLoadout(first, Facility::Barracks, UnitType::Spearman) == Decision::Accepted, "switch to spear");
    Require(!game.GetPlayers().at(first).Ready, "changing troop invalidates ready");
    Require(game.ChooseLoadout(second, Facility::ArcheryRange, UnitType::Archer) == Decision::Accepted, "archer seat");
    Require(game.Disconnect(second), "leave lobby");
    const auto replacement = game.Connect();
    Require(replacement > second, "new player must get a new ID");
    Require(game.ChooseLoadout(replacement, Facility::ArcheryRange, UnitType::Archer) == Decision::Accepted,
        "leaving lobby releases seat");
    Require(game.SetReady(replacement, true) == Decision::Accepted && game.GetPhase() == Phase::Lobby,
        "cannot start with an unready player");
    Require(game.SetReady(first, true) == Decision::Accepted && game.GetPhase() == Phase::InProgress, "start");
    Require(game.ChooseLoadout(first, Facility::Barracks, UnitType::Swordsman) == Decision::WrongPhase &&
        game.Connect() == 0, "late join and loadout change must not alter an active game");
}

void FiveSeatStarter()
{
    FivePlayerMatch match;
    auto& game = match.Game;
    const auto starting = game.GetAvailableResources();
    Require(game.GetUnits().size() == 5 && match.MainBase() != 0, "five farmers and a main base at start");
    Require(game.BeginConstruction(match.Team[0], match.Farmer(1), Facility::Barracks).Status == Decision::NotOwned,
        "players may not build with someone else's farmer");
    std::array<EntityId, 5> buildings{};
    for (std::size_t i = 0; i < buildings.size(); ++i)
    {
        // Each player spends the next seat's construction reserve, not their own.
        const auto builder = (i + 1) % buildings.size();
        const auto order = game.BeginConstruction(match.Team[builder], match.Farmer(builder), match.Seats[i]);
        Require(order.Status == Decision::Accepted, "any farmer can build every seat's first facility");
        buildings[i] = order.Building;
        Require(game.BeginConstruction(match.Team[builder], match.Farmer(builder), match.Seats[builder]).Status ==
            Decision::Busy, "one farmer cannot start two builds");
    }
    Require(game.Train(match.Team[0], buildings[0], UnitType::Swordsman) == Decision::InvalidTarget,
        "cannot train at an unfinished facility");
    Advance(game, 90);
    Require(game.Train(match.Team[1], buildings[0], UnitType::Swordsman) == Decision::InvalidLoadout,
        "another player may not use the barracks seat");
    Require(game.Train(match.Team[0], buildings[0], UnitType::Spearman) == Decision::InvalidLoadout,
        "weapon choice is locked");
    Require(game.Train(match.Team[0], buildings[1], UnitType::Swordsman) == Decision::InvalidTarget,
        "a troop requires its corresponding facility");
    for (std::size_t i = 0; i < buildings.size(); ++i)
    {
        Require(game.Train(match.Team[i], buildings[i], match.Troops[i]) == Decision::Accepted,
            "all seats can train the first soldier without waiting on income");
        Require(game.Train(match.Team[i], buildings[i], match.Troops[i]) == Decision::Busy,
            "the training position is occupied");
    }
    Require(game.GetStarterReserve() == Resources{} && game.GetAvailableResources() == starting,
        "starter costs must not debit general stockpile");
    Advance(game, 60);
    for (std::size_t i = 0; i < buildings.size(); ++i)
    {
        const auto troop = FindTroop(game, match.Team[i], match.Troops[i]);
        Require(troop != 0 && game.CanCommand(match.Team[i], troop) &&
            !game.CanCommand(match.Team[(i + 1) % buildings.size()], troop), "trained troop ownership");
        Require(game.GetUnits().at(troop).SpawnBuilding == buildings[i] &&
            game.GetUnits().at(match.Farmer(i)).SpawnBuilding == 0, "spawn comes from the actual training facility");
    }
    Require(game.Train(match.Team[0], buildings[0], UnitType::Swordsman) == Decision::InsufficientResources,
        "additional training cannot reuse a starter reserve");
}

void SharedSpending()
{
    FivePlayerMatch match;
    auto& game = match.Game;
    match.Build(0, Facility::Barracks);
    match.Build(1, Facility::ArcheryRange);
    Require(game.DeliverToMainBase({0, 100 - game.GetAvailableResources().Wood, 0}), "delivered wood");
    const auto first = game.BeginConstruction(match.Team[0], match.Farmer(0), Facility::Barracks);
    const auto second = game.BeginConstruction(match.Team[1], match.Farmer(1), Facility::ArcheryRange);
    Require(first.Status == Decision::Accepted && second.Status == Decision::InsufficientResources &&
        second.Building == 0 && game.GetAvailableResources().Wood == 0, "shared spend must be atomic");
    const auto left = game.GetAvailableResources();
    Require(!game.DeliverToMainBase({-1, 200, 0}) &&
        !game.DeliverToMainBase({std::numeric_limits<std::int32_t>::max(), 0, 0}) &&
        game.GetAvailableResources() == left, "invalid deliveries do not change balances");
}

void ResearchScopes()
{
    FivePlayerMatch match;
    auto& game = match.Game;
    const auto player = match.Team[0];
    const auto other = match.Team[1];
    const auto barracks = match.Build(0, Facility::Barracks);
    const auto base = match.MainBase();
    Require(game.Research(other, barracks, Technology::SwordArmor) == Decision::InvalidLoadout,
        "military research belongs to the selected troop");
    Require(game.Research(player, base, Technology::SwordArmor) == Decision::InvalidTarget &&
        game.Research(player, barracks, Technology::CarryCapacity) == Decision::InvalidTarget,
        "military and economy research require different facilities");
    Require(game.Research(player, base, Technology::CarryCapacity) == Decision::InsufficientResources,
        "research cannot spend starter resources");
    Require(game.DeliverToMainBase({250, 150, 200}), "research budget");
    const auto secondBarracks = match.Build(1, Facility::Barracks);
    Require(game.Train(player, barracks, UnitType::Swordsman) == Decision::Accepted &&
        game.Research(player, barracks, Technology::SwordArmor) == Decision::Accepted,
        "training and research are independent slots");
    Require(game.Research(other, base, Technology::CarryCapacity) == Decision::Accepted, "any player can upgrade economy");
    const auto paid = game.GetAvailableResources();
    Require(game.Research(player, base, Technology::CarryCapacity) == Decision::ResearchInProgress &&
        game.Research(player, secondBarracks, Technology::SwordArmor) == Decision::ResearchInProgress &&
        game.GetAvailableResources() == paid, "duplicate research may not charge twice");
    Advance(game, game.GetBuildings().at(barracks).Training->Seconds);
    const auto existing = FindTroop(game, player, UnitType::Swordsman);
    Require(existing != 0 && game.UnitArmorBonus(existing) == 0 && game.FarmerCarryCapacity() == 10,
        "unfinished research grants nothing");
    Advance(game, game.GetBuildings().at(base).Research->Seconds);
    Require(game.UnitArmorBonus(existing) == 1 && game.UnitArmorBonus(match.Farmer(0)) == 0 &&
        game.FarmerCarryCapacity() == 15, "completed research has the correct scope");
    Require(game.Research(player, base, Technology::CarryCapacity) == Decision::AlreadyResearched &&
        game.Research(player, secondBarracks, Technology::SwordArmor) == Decision::AlreadyResearched,
        "completed research is recorded beyond any one building");
    Require(game.Train(player, secondBarracks, UnitType::Swordsman) == Decision::Accepted, "new sword after research");
    Advance(game, game.GetBuildings().at(secondBarracks).Training->Seconds);
    const auto created = FindTroop(game, player, UnitType::Swordsman);
    Require(created != existing && game.UnitArmorBonus(created) == 1, "future swords inherit research");

    FivePlayerMatch spearMatch{UnitType::Spearman};
    const auto spearBarracks = spearMatch.Build(0, Facility::Barracks);
    Require(spearMatch.Game.Research(spearMatch.Team[0], spearBarracks, Technology::SwordArmor) ==
        Decision::InvalidLoadout, "the barracks alone cannot grant sword research to a spear player");
}

void VerifyResearchEffect(Technology upgrade, const UnitBonuses& bonus)
{
    switch (upgrade)
    {
    case Technology::SwordArmor:
        Require(bonus.ApplyArmor(7) == 6, "sword armor reduces an incoming hit");
        break;
    case Technology::SpearMountedDamage:
        Require(bonus.ApplyAttackDamage(48, true) == 60 &&
            bonus.ApplyAttackDamage(20, false) == 20 && bonus.ApplyAttackDamage(19, false) == 19,
            "spear research improves mounted damage only, not infantry or building damage");
        break;
    case Technology::ArcherDamage:
        Require(bonus.ApplyAttackDamage(18, false) == 22 && bonus.ApplyAttackDamage(14, false) == 18 &&
            bonus.ApplyAttackDamage(18, true) == 22, "archer research increases ordinary hit damage");
        break;
    case Technology::KnightSpeed:
        Require(std::abs(bonus.ApplyMoveSpeed(710) - 816.5) < 0.0001, "knight research improves world speed");
        break;
    case Technology::RamArmor:
        Require(bonus.ApplyArmor(18) == 14 && bonus.ApplyArmor(2) == 1, "ram armor cannot make a hit harmless");
        break;
    case Technology::GuardEscort:
        Require(UnitBonuses{}.RedirectedDamage(18, 8) == 8 && bonus.RedirectedDamage(18, 8) == 12 &&
            bonus.RedirectedDamage(14, 8) == 11 && bonus.RedirectedDamage(3, 8) == 2 &&
            bonus.RedirectedDamage(1, 8) == 0, "upgraded guard absorbs more without consuming a whole hit");
        break;
    default:
        Require(false, "unhandled military research effect");
    }
}

void PerTroopResearch()
{
    struct ResearchCase
    {
        std::size_t Slot;
        UnitType Troop;
        Technology Upgrade;
        UnitBonuses Expected;
    };
    constexpr std::array cases{
        ResearchCase{0, UnitType::Swordsman, Technology::SwordArmor, {.Armor = 1}},
        ResearchCase{0, UnitType::Spearman, Technology::SpearMountedDamage, {.MountedDamage = 12}},
        ResearchCase{1, UnitType::Archer, Technology::ArcherDamage, {.AttackDamage = 4}},
        ResearchCase{2, UnitType::Knight, Technology::KnightSpeed, {.MoveSpeedPercent = 15}},
        ResearchCase{3, UnitType::Ram, Technology::RamArmor, {.Armor = 4}},
        ResearchCase{4, UnitType::Guard, Technology::GuardEscort, {.EscortShare = 4}},
    };
    for (const auto& test : cases)
    {
        FivePlayerMatch match{test.Troop == UnitType::Spearman ? UnitType::Spearman : UnitType::Swordsman};
        auto& game = match.Game;
        const auto player = match.Team[test.Slot];
        const auto otherSlot = (test.Slot + 1) % match.Team.size();
        const auto other = match.Team[otherSlot];
        const auto facility = match.Seats[test.Slot];
        const auto* spec = catalog::ResearchFor(facility, test.Troop);
        const auto* carry = catalog::ResearchFor(Facility::MainBase, test.Troop);
        Require(spec && spec->Type == test.Upgrade && carry && carry->Type == Technology::CarryCapacity &&
            !catalog::ResearchFor(facility, match.Troops[otherSlot]), "catalog selection is scoped to the locked troop");

        const auto build = game.BeginConstruction(other, match.Farmer(otherSlot), facility);
        const auto starterStock = game.GetAvailableResources();
        Require(build.Status == Decision::Accepted &&
            game.Research(player, build.Building, test.Upgrade) == Decision::InvalidTarget &&
            game.Research(player, match.MainBase(), test.Upgrade) == Decision::InvalidTarget,
            "military research needs its own kind of finished building");
        Advance(game, game.GetBuildings().at(build.Building).ConstructionSeconds);
        Require(game.Research(player, build.Building, Technology::None) == Decision::InvalidTarget &&
            game.Research(player, build.Building, test.Upgrade) == Decision::InsufficientResources &&
            game.GetAvailableResources() == starterStock && !game.GetBuildings().at(build.Building).Research,
            "unknown upgrades are invalid and research cannot use starter reserves");

        Require(game.DeliverToMainBase({1'000, 1'000, 1'000}), "fund research");
        const auto funded = game.GetAvailableResources();
        Require(game.Research(other, build.Building, test.Upgrade) == Decision::InvalidLoadout &&
            game.Disconnect(player) && game.Research(player, build.Building, test.Upgrade) == Decision::PlayerUnavailable &&
            game.Reconnect(player), "even a funded facility requires the correct connected seat");
        if (facility == Facility::Barracks)
        {
            const auto wrong = test.Upgrade == Technology::SwordArmor
                ? Technology::SpearMountedDamage : Technology::SwordArmor;
            Require(game.Research(player, build.Building, wrong) == Decision::InvalidLoadout,
                "each Barracks variant rejects the other variant's research");
        }
        Require(game.GetAvailableResources() == funded && !game.GetBuildings().at(build.Building).Research,
            "denied orders spend nothing and leave no job");

        const auto spare = match.Build(otherSlot, facility);
        const auto teammateFacility = match.Build(test.Slot, match.Seats[otherSlot]);
        const auto train = [&](std::size_t slot, EntityId building)
        {
            Require(game.Train(match.Team[slot], building, match.Troops[slot]) == Decision::Accepted,
                "train a unit for research coverage");
            Advance(game, game.GetBuildings().at(building).Training->Seconds);
            return FindTroop(game, match.Team[slot], match.Troops[slot]);
        };
        const auto existing = train(test.Slot, spare);
        const auto teammate = train(otherSlot, teammateFacility);
        const auto before = game.GetAvailableResources();
        const auto oncePaid = Resources{
            before.Food - spec->Cost.Food, before.Wood - spec->Cost.Wood, before.Gold - spec->Cost.Gold};
        Require(existing != 0 && teammate != 0 &&
            game.Research(player, build.Building, test.Upgrade) == Decision::Accepted,
            "troop owner can research at a team facility");
        const auto& job = game.GetBuildings().at(build.Building).Research;
        Require(job && job->Seconds == spec->Seconds && game.GetAvailableResources() == oncePaid,
            "research uses exactly the catalog cost and time");
        Require(game.Research(player, spare, test.Upgrade) == Decision::ResearchInProgress &&
            game.Research(player, build.Building, test.Upgrade) == Decision::ResearchInProgress &&
            game.GetAvailableResources() == oncePaid, "in-progress duplicate cannot queue or spend at any building");

        Advance(game, spec->Seconds - 1);
        Require(game.GetUnitBonuses(existing) == UnitBonuses{} &&
            game.ReportFriendlyBuildingDestroyed(build.Building) && game.GetAvailableResources() == oncePaid,
            "destroying the facility cancels unfinished research without a refund");
        Advance(game, 1);
        Require(!game.GetPlayers().at(player).Research.contains(test.Upgrade) &&
            game.GetUnitBonuses(existing) == UnitBonuses{} &&
            game.Research(player, spare, test.Upgrade) == Decision::Accepted, "cancellation releases the retry");
        Advance(game, spec->Seconds);
        Require(game.GetUnitBonuses(existing) == test.Expected && game.GetUnitBonuses(teammate) == UnitBonuses{} &&
            game.GetUnitBonuses(match.Farmer(test.Slot)) == UnitBonuses{}, "completion upgrades only the owner's troop");
        VerifyResearchEffect(test.Upgrade, game.GetUnitBonuses(existing));

        Require(game.ReportFriendlyBuildingDestroyed(spare), "remove the completed tech's building");
        const auto rebuilt = match.Build(otherSlot, facility);
        const auto afterRebuild = game.GetAvailableResources();
        Require(game.Research(player, rebuilt, test.Upgrade) == Decision::AlreadyResearched &&
            game.GetAvailableResources() == afterRebuild && game.GetUnitBonuses(existing) == test.Expected,
            "completed research outlives the building and cannot be purchased again");
        const auto later = train(test.Slot, rebuilt);
        Require(later > existing && game.GetUnitBonuses(later) == test.Expected, "later units inherit the upgrade");

        Require(game.Research(other, match.MainBase(), carry->Type) == Decision::Accepted, "queue team research");
        Advance(game, carry->Seconds);
        Require(game.GetTeamResearch().contains(carry->Type) && game.FarmerCarryCapacity() == 15,
            "military research does not interfere with team economy");
        const auto* teammateSpec = catalog::ResearchFor(match.Seats[otherSlot], match.Troops[otherSlot]);
        Require(teammateSpec && game.Research(other, teammateFacility, teammateSpec->Type) == Decision::Accepted &&
            game.ReportEnemyBaseDestroyed() && game.ResetRound() &&
            game.GetPlayers().at(player).Research.empty() && game.GetTeamResearch().empty() &&
            game.GetBuildings().empty() && game.GetUnitBonuses(later) == UnitBonuses{} &&
            game.FarmerCarryCapacity() == 10, "round reset discards active jobs and completed personal and team tech");

        match.StartRound();
        const auto newFacility = match.Build(otherSlot, facility);
        const auto newTroop = train(test.Slot, newFacility);
        Require(newTroop > later && game.GetUnitBonuses(newTroop) == UnitBonuses{} && game.FarmerCarryCapacity() == 10 &&
            game.DeliverToMainBase({100, 100, 100}) &&
            game.Research(player, newFacility, test.Upgrade) == Decision::Accepted, "next round starts unupgraded");
    }
}

void PopulationAndCancellation()
{
    FivePlayerMatch match;
    auto& game = match.Game;
    const auto player = match.Team[0];
    Require(game.DeliverToMainBase({1'000, 1'000, 1'000}), "test income");
    const auto first = match.Build(0, Facility::Barracks);
    const auto second = match.Build(1, Facility::Barracks);
    for (int count = 0; count < 11; ++count)
    {
        Require(game.Train(player, first, UnitType::Swordsman) == Decision::Accepted, "train up to the cap");
        Advance(game, game.GetBuildings().at(first).Training->Seconds);
    }
    Require(game.Train(player, first, UnitType::Swordsman) == Decision::Accepted &&
        game.Research(player, first, Technology::SwordArmor) == Decision::Accepted, "start queued work");
    Require(game.PopulationUsed(player) == 12 &&
        game.Train(player, second, UnitType::Swordsman) == Decision::PopulationLimit,
        "pending unit reserves population across all buildings");
    const auto paid = game.GetAvailableResources();
    Require(game.ReportFriendlyBuildingDestroyed(first) && game.PopulationUsed(player) == 11 &&
        game.GetAvailableResources() == paid, "destruction clears both jobs without refund");
    Require(game.Train(player, second, UnitType::Swordsman) == Decision::Accepted &&
        game.Research(player, second, Technology::SwordArmor) == Decision::Accepted, "new orders after destruction");
    Advance(game, 60);
    Require(game.PopulationUsed(player) == 12, "destroyed facility must not spawn troops");
}

void FarmerAndDisconnect()
{
    FivePlayerMatch match;
    auto& game = match.Game;
    const auto player = match.Team[0];
    const auto barracks = match.Build(0, Facility::Barracks);
    const auto farmer = match.Farmer(0);
    const auto site = game.BeginConstruction(player, farmer, Facility::Castle);
    Require(site.Status == Decision::Accepted && game.ReportUnitDied(farmer) &&
        !game.GetBuildings().contains(site.Building) && !game.CanCommand(player, farmer),
        "farmer death abandons the current build");
    const auto respawnDelay = game.GetPlayers().at(player).RespawnSeconds;
    Advance(game, respawnDelay - 1);
    Require(match.Farmer(0) == 0, "farmer must wait to respawn");
    Advance(game, 1);
    Require(match.Farmer(0) > farmer && game.CanCommand(player, match.Farmer(0)) && game.GetUnits().size() == 5,
        "exactly one new farmer for the same owner");
    Require(game.Train(player, barracks, UnitType::Swordsman) == Decision::Accepted && game.Disconnect(player),
        "disconnect after ordering a troop");
    Advance(game, game.GetBuildings().at(barracks).Training->Seconds);
    const auto troop = FindTroop(game, player, UnitType::Swordsman);
    Require(troop != 0 && !game.CanCommand(player, troop) && !game.CanCommand(match.Team[1], troop),
        "disconnect retains ownership but not control");
    Require(game.Train(player, barracks, UnitType::Swordsman) == Decision::PlayerUnavailable, "no offline orders");
}

void MatchOutcome()
{
    FivePlayerMatch match;
    auto& game = match.Game;
    const auto castle = match.Build(0, Facility::Castle);
    Require(game.ReportFriendlyBuildingDestroyed(castle) && game.GetPhase() == Phase::InProgress,
        "losing the castle is not defeat");
    Require(game.ReportEnemyBaseDestroyed() && game.GetPhase() == Phase::Victory, "enemy base decides victory");
    Require(!game.AdvanceOneSecond() && !game.DeliverToMainBase({50, 0, 0}) &&
        !game.ReportFriendlyBuildingDestroyed(match.MainBase()), "terminal decisions are final");
    FivePlayerMatch losingMatch;
    Require(losingMatch.Game.ReportFriendlyBuildingDestroyed(losingMatch.MainBase()) &&
        losingMatch.Game.GetPhase() == Phase::Defeat && !losingMatch.Game.ReportEnemyBaseDestroyed(),
        "losing the main base ends the match");
}

void RoomRejoinAndRematch()
{
    MatchRules game{2};
    const auto host = game.Connect();
    const auto guest = game.Connect();
    Require(game.ChooseLoadout(host, Facility::Barracks, UnitType::Swordsman) == Decision::Accepted &&
        game.ChooseLoadout(guest, Facility::ArcheryRange, UnitType::Archer) == Decision::Accepted &&
        game.SetReady(guest, true) == Decision::Accepted, "select and ready distinct military seats");
    Require(game.Disconnect(guest, true) && game.Connect() == 0 &&
        game.SetReady(host, true) == Decision::Accepted && game.GetPhase() == Phase::Lobby,
        "a reservation keeps the slot but does not ready an absent player");
    Require(game.SetReady(guest, true) == Decision::PlayerUnavailable && game.Reconnect(guest) &&
        !game.Reconnect(guest) && !game.GetPlayers().at(guest).Ready &&
        game.GetPlayers().at(guest).Troop == UnitType::Archer, "only an offline seat can be reclaimed");
    Require(game.SetReady(guest, true) == Decision::Accepted && game.GetPhase() == Phase::InProgress &&
        !game.ResetRound() && !game.ReleaseLobbyReservations(), "start once all seats are back and ready");

    const auto farmer = game.GetPlayers().at(guest).Farmer;
    const auto base = game.GetBuildings().begin()->first;
    Require(game.Disconnect(guest, true) &&
        game.BeginConstruction(guest, farmer, Facility::ArcheryRange).Status == Decision::PlayerUnavailable &&
        game.BeginOrderedConstruction(host, farmer, Facility::ArcheryRange).Status == Decision::NotOwned,
        "offline construction must have been accepted from the actual owner");
    const auto build = game.BeginOrderedConstruction(guest, farmer, Facility::ArcheryRange);
    Require(build.Status == Decision::Accepted, "accepted construction survives disconnect on the way to the plot");
    Advance(game, game.GetBuildings().at(build.Building).ConstructionSeconds);
    Require(game.Reconnect(guest) && game.CanCommand(guest, farmer) && !game.CanCommand(host, farmer) &&
        game.Train(guest, build.Building, UnitType::Archer) == Decision::Accepted &&
        game.Disconnect(guest), "rejoin restores control and pending production can continue offline");
    Advance(game, game.GetBuildings().at(build.Building).Training->Seconds);
    const auto troop = FindTroop(game, guest, UnitType::Archer);
    Require(troop > build.Building && game.ReportEnemyBaseDestroyed() && game.Reconnect(guest) && game.ResetRound(),
        "a returning player can reclaim the result and stay through reset");
    Require(game.GetPlayers().size() == 2 && game.GetPlayers().at(guest).Troop == UnitType::None &&
        !game.GetPlayers().at(host).Ready && !game.GetPlayers().at(guest).StarterTroopSpent &&
        game.GetUnits().empty() && game.GetBuildings().empty() && game.GetAvailableResources() == Resources{} &&
        game.GetElapsedSeconds() == 0, "round reset keeps identity but clears the prior round");
    Require(game.ChooseLoadout(host, Facility::Castle, UnitType::Guard) == Decision::Accepted &&
        game.ChooseLoadout(guest, Facility::Stable, UnitType::Knight) == Decision::Accepted &&
        game.SetReady(guest, true) == Decision::Accepted && game.SetReady(host, true) == Decision::Accepted &&
        game.GetPlayers().at(guest).Farmer > troop && game.GetBuildings().begin()->first > base &&
        !game.CanCommand(guest, farmer), "second round uses new unit and building IDs");

    Require(game.Disconnect(guest, true) && game.ReportFriendlyBuildingDestroyed(game.GetBuildings().begin()->first) &&
        game.ResetRound() && !game.Reconnect(guest), "reset frees seats that did not return");
    const auto replacement = game.Connect();
    Require(replacement > guest && game.Disconnect(replacement, true) && game.ReleaseLobbyReservations() &&
        !game.Reconnect(replacement) && game.Connect() > replacement, "released reservations cannot reuse a player ID");
}

void SoloRulesLoop()
{
    MatchRules game{1};
    const auto player = game.Connect();
    Require(game.ChooseLoadout(player, Facility::Barracks, UnitType::Swordsman) == Decision::Accepted &&
        game.SetReady(player, true) == Decision::Accepted && game.GetPhase() == Phase::InProgress,
        "a development room can start with one seat");
    const auto farmer = game.GetPlayers().at(player).Farmer;
    Require(game.GetUnits().size() == 1 && game.CanCommand(player, farmer), "solo farmer registered");
    Require(game.DeliverToMainBase({60, 10, 25}), "the world reports a resource delivery");
    const auto build = game.BeginConstruction(player, farmer, Facility::Barracks);
    Require(build.Status == Decision::Accepted, "solo construction");
    Advance(game, game.GetBuildings().at(build.Building).ConstructionSeconds);
    Require(game.Train(player, build.Building, UnitType::Swordsman) == Decision::Accepted, "solo production");
    Advance(game, game.GetBuildings().at(build.Building).Training->Seconds);
    Require(game.CanCommand(player, FindTroop(game, player, UnitType::Swordsman)), "solo player commands new troop");
    Require(game.ReportEnemyBaseDestroyed() && game.GetPhase() == Phase::Victory, "world event closes the solo loop");
}

struct Scenario
{
    std::string_view Name;
    void (*Run)();
};

constexpr std::array Scenarios{
    Scenario{"lobby_locks", LobbyLocks},
    Scenario{"five_seat_starter", FiveSeatStarter},
    Scenario{"shared_spending", SharedSpending},
    Scenario{"research_scopes", ResearchScopes},
    Scenario{"per_troop_research", PerTroopResearch},
    Scenario{"population_and_cancellation", PopulationAndCancellation},
    Scenario{"farmer_and_disconnect", FarmerAndDisconnect},
    Scenario{"match_outcome", MatchOutcome},
    Scenario{"room_rejoin_and_rematch", RoomRejoinAndRematch},
    Scenario{"solo_rules_loop", SoloRulesLoop},
};
}

int main(int argc, char** argv)
{
    bool ran = false;
    for (const auto& scenario : Scenarios)
    {
        if (argc == 1 || scenario.Name == argv[1])
        {
            scenario.Run();
            std::cout << "PASS " << scenario.Name << '\n';
            ran = true;
        }
    }
    return ran ? EXIT_SUCCESS : EXIT_FAILURE;
}
