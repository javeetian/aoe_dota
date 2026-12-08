#include "Rules/MatchRules.h"

#include "Rules/RulesCatalog.h"

#include <algorithm>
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

std::int32_t JobSeconds(const MatchRules& game, EntityId building, UnitType troop)
{
    const auto& state = game.GetBuildings().at(building);
    const auto slot = catalog::TrainingSlotFor(state.Type, troop);
    Require(slot >= 0 && slot < static_cast<int>(MaxTrainingSlots) && state.Training[slot],
        "expected a training job in the troop's slot");
    return state.Training[slot]->Seconds;
}

struct FivePlayerMatch
{
    MatchRules Game;
    std::array<PlayerId, 5> Team{};
    const std::array<Facility, 5> Seats{
        Facility::Barracks, Facility::ArcheryRange, Facility::Stable, Facility::Workshop, Facility::Castle
    };

    FivePlayerMatch()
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
            Require(Game.ChooseLoadout(Team[i], Seats[i]) == Decision::Accepted, "seat rejected");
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

std::int32_t CountTroops(const MatchRules& game, PlayerId owner, UnitType type)
{
    return static_cast<std::int32_t>(std::count_if(game.GetUnits().begin(), game.GetUnits().end(),
        [owner, type](const auto& entry)
        { return entry.second.Owner == owner && entry.second.Type == type; }));
}

void LobbyLocks()
{
    MatchRules game{2};
    const auto first = game.Connect();
    const auto second = game.Connect();
    Require(first > 0 && second > first && game.Connect() == 0, "prototype room limit");
    Require(game.SetReady(first, true) == Decision::InvalidLoadout, "ready without a seat");
    Require(game.ChooseLoadout(first, Facility::None) == Decision::InvalidLoadout &&
        game.ChooseLoadout(first, Facility::MainBase) == Decision::InvalidLoadout,
        "only the five military seats can be chosen");
    Require(game.ChooseLoadout(first, Facility::Barracks) == Decision::Accepted, "barracks seat");
    Require(game.SetReady(first, true) == Decision::Accepted, "first ready");
    Require(game.ChooseLoadout(second, Facility::Barracks) == Decision::SeatTaken,
        "only one player may own the barracks seat");
    Require(game.ChooseLoadout(first, Facility::Barracks) == Decision::Accepted &&
        game.GetPlayers().at(first).Ready, "re-selecting the same seat preserves ready");
    Require(game.ChooseLoadout(first, Facility::ArcheryRange) == Decision::Accepted &&
        !game.GetPlayers().at(first).Ready, "changing seats invalidates ready");
    Require(game.ChooseLoadout(second, Facility::Barracks) == Decision::Accepted, "barracks is free again");
    Require(game.Disconnect(second), "leave lobby");
    const auto replacement = game.Connect();
    Require(replacement > second, "new player must get a new ID");
    Require(game.ChooseLoadout(replacement, Facility::Barracks) == Decision::Accepted &&
        game.SetReady(replacement, true) == Decision::Accepted && game.GetPhase() == Phase::Lobby,
        "leaving lobby releases the seat and cannot start early");
    Require(game.SetReady(first, true) == Decision::Accepted && game.GetPhase() == Phase::InProgress, "start");
    Require(game.ChooseLoadout(first, Facility::Barracks) == Decision::WrongPhase &&
        game.Connect() == 0, "late join and seat change must not alter an active game");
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
        "another seat may not use the barracks");
    Require(game.Train(match.Team[0], buildings[1], UnitType::Swordsman) == Decision::InvalidTarget,
        "a troop requires its corresponding facility");

    Require(game.Train(match.Team[0], buildings[0], UnitType::Swordsman) == Decision::Accepted,
        "the barracks first infantry is free");
    Require(game.Train(match.Team[0], buildings[0], UnitType::Spearman) == Decision::InsufficientResources,
        "the second barracks slot is open, but a paid spear needs income");
    for (std::size_t i = 1; i < buildings.size(); ++i)
    {
        const auto troop = catalog::TrainableTroopAt(match.Seats[i], 0);
        Require(troop != UnitType::None, "each other seat has one troop");
        Require(game.Train(match.Team[i], buildings[i], troop) == Decision::Accepted,
            "all seats can train the first soldier without waiting on income");
        Require(game.Train(match.Team[i], buildings[i], troop) == Decision::Busy,
            "a single-slot facility is busy");
    }
    Require(game.GetStarterReserve() == Resources{} && game.GetAvailableResources() == starting,
        "starter costs must not debit general stockpile");
    Advance(game, 60);
    for (std::size_t i = 0; i < buildings.size(); ++i)
    {
        const auto troopType = catalog::TrainableTroopAt(match.Seats[i], 0);
        const auto troop = FindTroop(game, match.Team[i], troopType);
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
        "military research belongs to the barracks seat");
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
    Require(game.Research(player, barracks, Technology::SpearMountedDamage) == Decision::Busy,
        "both infantry techs are available, but one research slot is occupied");
    Require(game.Research(other, base, Technology::CarryCapacity) == Decision::Accepted, "any player can upgrade economy");
    const auto paid = game.GetAvailableResources();
    Require(game.Research(player, base, Technology::CarryCapacity) == Decision::ResearchInProgress &&
        game.Research(player, secondBarracks, Technology::SwordArmor) == Decision::ResearchInProgress &&
        game.GetAvailableResources() == paid, "duplicate research may not charge twice");
    Advance(game, JobSeconds(game, barracks, UnitType::Swordsman));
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
    Advance(game, JobSeconds(game, secondBarracks, UnitType::Swordsman));
    const auto created = FindTroop(game, player, UnitType::Swordsman);
    Require(created != existing && game.UnitArmorBonus(created) == 1, "future swords inherit research");

    const auto* spearTech = catalog::ResearchForSeat(Facility::Barracks, Facility::Barracks, 1);
    Require(spearTech && spearTech->Type == Technology::SpearMountedDamage,
        "the barracks exposes the second infantry tech");
    Require(game.Research(player, barracks, spearTech->Type) == Decision::Accepted,
        "the barracks seat can research both infantry techs in sequence");
    Advance(game, game.GetBuildings().at(barracks).Research->Seconds);
    Require(game.Train(player, barracks, UnitType::Spearman) == Decision::Accepted, "train a spear after research");
    Advance(game, JobSeconds(game, barracks, UnitType::Spearman));
    const auto spear = FindTroop(game, player, UnitType::Spearman);
    Require(spear != 0 && game.GetUnitBonuses(spear) == UnitBonuses{.MountedDamage = 12} &&
        game.GetUnitBonuses(existing) == UnitBonuses{.Armor = 1},
        "each infantry type receives only its own completed tech");
    Require(game.Research(other, barracks, Technology::SpearMountedDamage) == Decision::InvalidLoadout,
        "an archery seat cannot research the barracks techs");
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

void PerSeatResearch()
{
    struct ResearchCase
    {
        std::size_t Slot;
        int Index;
        UnitType Troop;
        Technology Upgrade;
        UnitBonuses Expected;
    };
    constexpr std::array cases{
        ResearchCase{0, 0, UnitType::Swordsman, Technology::SwordArmor, {.Armor = 1}},
        ResearchCase{0, 1, UnitType::Spearman, Technology::SpearMountedDamage, {.MountedDamage = 12}},
        ResearchCase{1, 0, UnitType::Archer, Technology::ArcherDamage, {.AttackDamage = 4}},
        ResearchCase{2, 0, UnitType::Knight, Technology::KnightSpeed, {.MoveSpeedPercent = 15}},
        ResearchCase{3, 0, UnitType::Ram, Technology::RamArmor, {.Armor = 4}},
        ResearchCase{4, 0, UnitType::Guard, Technology::GuardEscort, {.EscortShare = 4}},
    };
    for (const auto& test : cases)
    {
        FivePlayerMatch match;
        auto& game = match.Game;
        const auto player = match.Team[test.Slot];
        const auto otherSlot = (test.Slot + 1) % match.Team.size();
        const auto other = match.Team[otherSlot];
        const auto facility = match.Seats[test.Slot];
        const auto* spec = catalog::ResearchForSeat(facility, facility, test.Index);
        const auto* carry = catalog::ResearchForSeat(Facility::MainBase, facility, 0);
        Require(spec && spec->Type == test.Upgrade && spec->RequiredTroop == test.Troop &&
            carry && carry->Type == Technology::CarryCapacity &&
            catalog::ResearchForSeat(facility, match.Seats[otherSlot], test.Index) == nullptr,
            "catalog selection is scoped to the seat");

        const auto build = game.BeginConstruction(other, match.Farmer(otherSlot), facility);
        const auto starterStock = game.GetAvailableResources();
        Require(build.Status == Decision::Accepted &&
            game.Research(player, build.Building, test.Upgrade) == Decision::InvalidTarget &&
            game.Research(player, match.MainBase(), test.Upgrade) == Decision::InvalidTarget,
            "military research needs its own finished facility");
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
        Require(game.GetAvailableResources() == funded && !game.GetBuildings().at(build.Building).Research,
            "denied orders spend nothing and leave no job");

        const auto spare = match.Build(otherSlot, facility);
        Require(game.Train(player, spare, test.Troop) == Decision::Accepted, "train a unit for research coverage");
        Advance(game, JobSeconds(game, spare, test.Troop));
        const auto existing = FindTroop(game, player, test.Troop);

        const auto before = game.GetAvailableResources();
        const auto oncePaid = Resources{
            before.Food - spec->Cost.Food, before.Wood - spec->Cost.Wood, before.Gold - spec->Cost.Gold};
        Require(existing != 0 &&
            game.Research(player, build.Building, test.Upgrade) == Decision::Accepted,
            "seat owner can research at a team facility");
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
        Require(game.GetUnitBonuses(existing) == test.Expected &&
            game.GetUnitBonuses(match.Farmer(test.Slot)) == UnitBonuses{},
            "completion upgrades only the owner's unit of that type");
        VerifyResearchEffect(test.Upgrade, game.GetUnitBonuses(existing));

        Require(game.ReportFriendlyBuildingDestroyed(spare), "remove the completed tech's building");
        const auto rebuilt = match.Build(otherSlot, facility);
        const auto afterRebuild = game.GetAvailableResources();
        Require(game.Research(player, rebuilt, test.Upgrade) == Decision::AlreadyResearched &&
            game.GetAvailableResources() == afterRebuild && game.GetUnitBonuses(existing) == test.Expected,
            "completed research outlives the building and cannot be purchased again");
        Require(game.Train(player, rebuilt, test.Troop) == Decision::Accepted, "later units train after research");
        Advance(game, JobSeconds(game, rebuilt, test.Troop));
        const auto later = FindTroop(game, player, test.Troop);
        Require(later > existing && game.GetUnitBonuses(later) == test.Expected, "later units inherit the upgrade");

        Require(game.Research(other, match.MainBase(), carry->Type) == Decision::Accepted, "queue team research");
        Advance(game, carry->Seconds);
        Require(game.GetTeamResearch().contains(carry->Type) && game.FarmerCarryCapacity() == 15,
            "military research does not interfere with team economy");
        Require(game.Research(other, match.MainBase(), Technology::CarryCapacity) == Decision::AlreadyResearched,
            "team research is global");
        Require(game.ReportEnemyBaseDestroyed() && game.ResetRound() &&
            game.GetPlayers().at(player).Research.empty() && game.GetTeamResearch().empty() &&
            game.GetBuildings().empty() && game.GetUnitBonuses(later) == UnitBonuses{} &&
            game.FarmerCarryCapacity() == 10, "round reset discards active jobs and completed personal and team tech");

        match.StartRound();
        const auto newFacility = match.Build(otherSlot, facility);
        Require(game.Train(player, newFacility, test.Troop) == Decision::Accepted, "next round trains again");
        Advance(game, JobSeconds(game, newFacility, test.Troop));
        const auto newTroop = FindTroop(game, player, test.Troop);
        Require(newTroop > later && game.GetUnitBonuses(newTroop) == UnitBonuses{} &&
            game.FarmerCarryCapacity() == 10 && game.DeliverToMainBase({100, 100, 100}) &&
            game.Research(player, newFacility, test.Upgrade) == Decision::Accepted, "next round starts unupgraded");
    }
}

void DualBarracksSlots()
{
    FivePlayerMatch match;
    auto& game = match.Game;
    const auto player = match.Team[0];
    Require(game.DeliverToMainBase({1'000, 1'000, 1'000}), "test income");
    const auto barracks = match.Build(0, Facility::Barracks);
    Require(game.Train(player, barracks, UnitType::Swordsman) == Decision::Accepted &&
        game.Train(player, barracks, UnitType::Spearman) == Decision::Accepted,
        "one barracks trains sword and spear in parallel");
    Require(game.PopulationUsed(player) == 2 &&
        game.GetBuildings().at(barracks).Training[0] && game.GetBuildings().at(barracks).Training[1],
        "both infantry slots are occupied");
    Require(game.Train(player, barracks, UnitType::Swordsman) == Decision::Busy &&
        game.Train(player, barracks, UnitType::Spearman) == Decision::Busy,
        "the same type cannot use the other slot");
    Advance(game, JobSeconds(game, barracks, UnitType::Swordsman));
    const auto firstSword = FindTroop(game, player, UnitType::Swordsman);
    const auto firstSpear = FindTroop(game, player, UnitType::Spearman);
    Require(firstSword != 0 && firstSpear != 0 &&
        game.GetUnits().at(firstSword).SpawnBuilding == barracks &&
        game.GetUnits().at(firstSpear).SpawnBuilding == barracks,
        "both jobs spawn beside the producing barracks");

    const auto second = match.Build(1, Facility::Barracks);
    Require(game.Train(player, second, UnitType::Swordsman) == Decision::Accepted &&
        game.Train(player, second, UnitType::Spearman) == Decision::Accepted &&
        game.PopulationUsed(player) == 4, "a second barracks adds two more jobs");
    const auto paid = game.GetAvailableResources();
    Require(game.ReportFriendlyBuildingDestroyed(second) && game.PopulationUsed(player) == 2 &&
        game.GetAvailableResources() == paid, "destruction clears both pending jobs without refund");
    Advance(game, 30);
    Require(CountTroops(game, player, UnitType::Swordsman) == 1 &&
        CountTroops(game, player, UnitType::Spearman) == 1, "destroyed barracks must not spawn its jobs");

    const auto archery = match.Build(1, Facility::ArcheryRange);
    Require(game.Train(match.Team[1], archery, UnitType::Archer) == Decision::Accepted,
        "the archery seat returns to its single slot");
    Require(game.GetBuildings().at(archery).Training[0] && !game.GetBuildings().at(archery).Training[1],
        "non-barracks facilities only use the first slot");
    Require(game.Train(match.Team[1], archery, UnitType::Archer) == Decision::Busy,
        "the single archery slot is busy");
    Require(game.Train(player, archery, UnitType::Archer) == Decision::InvalidLoadout &&
        game.Train(match.Team[1], barracks, UnitType::Swordsman) == Decision::InvalidLoadout,
        "seat permissions still gate cross-facility training");
    Advance(game, JobSeconds(game, archery, UnitType::Archer));
    Require(CountTroops(game, match.Team[1], UnitType::Archer) == 1, "one archer spawned");
}

void StarterInfantryReserve()
{
    FivePlayerMatch match;
    auto& game = match.Game;
    Require(game.GetStarterReserve() == Resources{170, 700, 205}, "five-seat starter envelope");
    const auto barracks = match.Build(0, Facility::Barracks);
    Require(game.GetStarterReserve() == Resources{170, 600, 205}, "barracks construction reserve is spent");
    Require(game.Train(match.Team[0], barracks, UnitType::Swordsman) == Decision::Accepted,
        "first infantry of either type is free");
    Require(game.GetStarterReserve() == Resources{130, 580, 185},
        "the first infantry removes the barracks troop envelope");
    Require(game.GetAvailableResources() == Resources{25, 50, 0}, "the free unit does not debit stock");
    Require(game.Train(match.Team[0], barracks, UnitType::Spearman) == Decision::InsufficientResources,
        "a paid spear needs its resource cost");
    Require(game.DeliverToMainBase({40, 0, 0}), "deliver food");
    Require(game.Train(match.Team[0], barracks, UnitType::Spearman) == Decision::Accepted &&
        game.GetAvailableResources() == Resources{25, 30, 0}, "the second infantry pays exactly the catalog cost");

    FivePlayerMatch spearFirst;
    auto& spearGame = spearFirst.Game;
    const auto spearBarracks = spearFirst.Build(0, Facility::Barracks);
    Require(spearGame.Train(spearFirst.Team[0], spearBarracks, UnitType::Spearman) == Decision::Accepted &&
        spearGame.GetAvailableResources() == Resources{25, 50, 0},
        "a spear first is also a free first infantry");
    Require(spearGame.Train(spearFirst.Team[0], spearBarracks, UnitType::Swordsman) == Decision::InsufficientResources,
        "the free unit is consumed by the first trained type");
    Require(spearGame.DeliverToMainBase({40, 0, 20}), "fund a paid sword");
    Require(spearGame.Train(spearFirst.Team[0], spearBarracks, UnitType::Swordsman) == Decision::Accepted &&
        spearGame.GetAvailableResources() == Resources{25, 50, 0},
        "the second infantry pays for the other type without a second free unit");

    FivePlayerMatch lostFree;
    auto& lostGame = lostFree.Game;
    const auto lostBarracks = lostFree.Build(0, Facility::Barracks);
    Require(lostGame.Train(lostFree.Team[0], lostBarracks, UnitType::Swordsman) == Decision::Accepted &&
        lostGame.ReportFriendlyBuildingDestroyed(lostBarracks), "the free job is lost with its building");
    Require(lostGame.DeliverToMainBase({200, 100, 0}), "fund a replacement barracks");
    const auto rebuilt = lostFree.Build(0, Facility::Barracks);
    Require(lostGame.Train(lostFree.Team[0], rebuilt, UnitType::Swordsman) == Decision::InsufficientResources,
        "destroying the free order does not grant a second free infantry");
}

void PopulationAndCancellation()
{
    FivePlayerMatch match;
    auto& game = match.Game;
    const auto player = match.Team[0];
    Require(game.DeliverToMainBase({1'000, 1'000, 1'000}), "test income");
    const auto first = match.Build(0, Facility::Barracks);
    const auto second = match.Build(1, Facility::Barracks);
    for (int count = 0; count < 10; ++count)
    {
        Require(game.Train(player, first, UnitType::Swordsman) == Decision::Accepted, "train up to the cap");
        Advance(game, JobSeconds(game, first, UnitType::Swordsman));
    }
    Require(game.Train(player, first, UnitType::Swordsman) == Decision::Accepted &&
        game.Train(player, first, UnitType::Spearman) == Decision::Accepted &&
        game.Research(player, first, Technology::SwordArmor) == Decision::Accepted,
        "start two training jobs and one research");
    Require(game.PopulationUsed(player) == 12 &&
        game.Train(player, second, UnitType::Swordsman) == Decision::PopulationLimit,
        "pending units reserve population across all buildings and slots");
    const auto paid = game.GetAvailableResources();
    Require(game.ReportFriendlyBuildingDestroyed(first) && game.PopulationUsed(player) == 10 &&
        game.GetAvailableResources() == paid, "destruction clears two training jobs and research without refund");
    Require(game.Train(player, second, UnitType::Swordsman) == Decision::Accepted &&
        game.Train(player, second, UnitType::Spearman) == Decision::Accepted &&
        game.Research(player, second, Technology::SwordArmor) == Decision::Accepted, "new orders after destruction");
    Advance(game, 60);
    Require(game.PopulationUsed(player) == 12 &&
        CountTroops(game, player, UnitType::Swordsman) == 11 &&
        CountTroops(game, player, UnitType::Spearman) == 1,
        "the destroyed facility must not spawn its pending jobs");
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
    Require(game.DeliverToMainBase({1'000, 1'000, 1'000}), "fund both jobs");
    Require(game.Train(player, barracks, UnitType::Swordsman) == Decision::Accepted &&
        game.Train(player, barracks, UnitType::Spearman) == Decision::Accepted &&
        game.Disconnect(player), "disconnect after ordering both infantry");
    Advance(game, JobSeconds(game, barracks, UnitType::Swordsman));
    const auto sword = FindTroop(game, player, UnitType::Swordsman);
    const auto spear = FindTroop(game, player, UnitType::Spearman);
    Require(sword != 0 && spear != 0 && !game.CanCommand(player, sword) && !game.CanCommand(match.Team[1], sword) &&
        !game.CanCommand(player, spear) && !game.CanCommand(match.Team[1], spear),
        "disconnect retains ownership of both jobs but not control");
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
    Require(game.ChooseLoadout(host, Facility::Barracks) == Decision::Accepted &&
        game.ChooseLoadout(guest, Facility::ArcheryRange) == Decision::Accepted &&
        game.SetReady(guest, true) == Decision::Accepted, "select and ready distinct military seats");
    Require(game.Disconnect(guest, true) && game.Connect() == 0 &&
        game.SetReady(host, true) == Decision::Accepted && game.GetPhase() == Phase::Lobby,
        "a reservation keeps the slot but does not ready an absent player");
    Require(game.SetReady(guest, true) == Decision::PlayerUnavailable && game.Reconnect(guest) &&
        !game.Reconnect(guest) && !game.GetPlayers().at(guest).Ready &&
        game.GetPlayers().at(guest).Seat == Facility::ArcheryRange, "only an offline seat can be reclaimed");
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
    Advance(game, JobSeconds(game, build.Building, UnitType::Archer));
    const auto troop = FindTroop(game, guest, UnitType::Archer);
    Require(troop > build.Building && game.ReportEnemyBaseDestroyed() && game.Reconnect(guest) && game.ResetRound(),
        "a returning player can reclaim the result and stay through reset");
    Require(game.GetPlayers().size() == 2 && game.GetPlayers().at(guest).Seat == Facility::None &&
        !game.GetPlayers().at(host).Ready && !game.GetPlayers().at(guest).StarterTroopSpent &&
        game.GetUnits().empty() && game.GetBuildings().empty() && game.GetAvailableResources() == Resources{} &&
        game.GetElapsedSeconds() == 0, "round reset keeps identity but clears the prior round");
    Require(game.ChooseLoadout(host, Facility::Castle) == Decision::Accepted &&
        game.ChooseLoadout(guest, Facility::Stable) == Decision::Accepted &&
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
    Require(game.ChooseLoadout(player, Facility::Barracks) == Decision::Accepted &&
        game.SetReady(player, true) == Decision::Accepted && game.GetPhase() == Phase::InProgress,
        "a development room can start with one seat");
    const auto farmer = game.GetPlayers().at(player).Farmer;
    Require(game.GetUnits().size() == 1 && game.CanCommand(player, farmer), "solo farmer registered");
    Require(game.DeliverToMainBase({100, 60, 40}), "the world reports a resource delivery");
    const auto build = game.BeginConstruction(player, farmer, Facility::Barracks);
    Require(build.Status == Decision::Accepted, "solo construction");
    Advance(game, game.GetBuildings().at(build.Building).ConstructionSeconds);
    Require(game.Train(player, build.Building, UnitType::Swordsman) == Decision::Accepted &&
        game.Train(player, build.Building, UnitType::Spearman) == Decision::Accepted, "solo dual infantry");
    Advance(game, JobSeconds(game, build.Building, UnitType::Swordsman));
    Require(game.CanCommand(player, FindTroop(game, player, UnitType::Swordsman)) &&
        game.CanCommand(player, FindTroop(game, player, UnitType::Spearman)), "solo player commands both infantry");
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
    Scenario{"per_seat_research", PerSeatResearch},
    Scenario{"dual_barracks_slots", DualBarracksSlots},
    Scenario{"starter_infantry_reserve", StarterInfantryReserve},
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
