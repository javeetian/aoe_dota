#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>

namespace empire::rules
{
using PlayerId = std::int32_t;
using EntityId = std::int32_t;

inline constexpr std::int32_t MaxPlayers = 5;
inline constexpr std::size_t MaxTrainingSlots = 2;

enum class Facility : std::uint8_t
{
    None, MainBase, Barracks, ArcheryRange, Stable, Workshop, Castle
};

enum class Nation : std::uint8_t
{
    None, France, Britain, China, HolyRoman, Saracen
};

enum class UnitType : std::uint8_t
{
    None, Farmer, Swordsman, Spearman, Archer, Knight, Ram, Guard
};

enum class Technology : std::uint8_t
{
    None, CarryCapacity, SwordArmor, SpearMountedDamage, ArcherDamage, KnightSpeed, RamArmor, GuardEscort
};

enum class Phase : std::uint8_t
{
    Lobby, InProgress, Victory, Defeat
};

enum class Decision : std::uint8_t
{
    Accepted, InvalidCommand, WrongPhase, PlayerUnavailable, InvalidLoadout, SeatTaken,
    InvalidTarget, NotOwned, Busy, InsufficientResources, PopulationLimit, ResearchInProgress,
    AlreadyResearched
};

struct Resources
{
    std::int32_t Food = 0;
    std::int32_t Wood = 0;
    std::int32_t Gold = 0;

    friend constexpr bool operator==(const Resources&, const Resources&) = default;
};

struct UnitBonuses
{
    std::int32_t Armor = 0;
    std::int32_t AttackDamage = 0;
    std::int32_t MountedDamage = 0;
    std::int32_t MoveSpeedPercent = 0;
    std::int32_t EscortShare = 0;

    std::int32_t ApplyAttackDamage(std::int32_t baseDamage, bool mountedTarget) const;
    double ApplyMoveSpeed(double baseSpeed) const;
    std::int32_t ApplyArmor(std::int32_t damage) const;
    std::int32_t RedirectedDamage(std::int32_t damage, std::int32_t baseCap) const;

    friend constexpr bool operator==(const UnitBonuses&, const UnitBonuses&) = default;
};

struct PlayerState
{
    Facility Seat = Facility::None;
    Nation Nation = Nation::France;
    bool Ready = false;
    bool Connected = true;
    bool StarterBuildingSpent = false;
    bool StarterTroopSpent = false;
    EntityId Farmer = 0;
    std::int32_t RespawnSeconds = 0;
    std::set<Technology> Research;
};

struct UnitState
{
    PlayerId Owner;
    UnitType Type;
    EntityId SpawnBuilding;
};

struct TrainingJob
{
    PlayerId Owner;
    UnitType Type;
    std::int32_t Seconds;
};

struct ResearchJob
{
    PlayerId Owner;
    Technology Upgrade;
    std::int32_t Seconds;
};

struct BuildingState
{
    Facility Type;
    EntityId Builder = 0;
    std::int32_t ConstructionSeconds = 0;
    std::array<std::optional<TrainingJob>, MaxTrainingSlots> Training{};
    std::optional<ResearchJob> Research;
};

struct ConstructionOrder
{
    Decision Status;
    EntityId Building = 0;
};

// One instance per authoritative match. The adapter serializes calls on the game thread.
class MatchRules final
{
public:
    explicit MatchRules(std::int32_t requiredPlayers = MaxPlayers);

    PlayerId Connect();
    bool Disconnect(PlayerId player, bool reserveLobbySeat = false);
    // The room adapter authenticates the new connection before using this ID.
    bool Reconnect(PlayerId player);
    bool ReleaseLobbyReservations();
    bool ResetRound();
    Decision ChooseLoadout(PlayerId player, Facility seat);
    Decision ChooseNation(PlayerId player, Nation nation);
    Decision SetReady(PlayerId player, bool ready);

    // Called only after the world has validated the construction site.
    ConstructionOrder BeginConstruction(PlayerId player, EntityId farmer, Facility facility);
    // Arrival of a world order already accepted from the owner while connected.
    ConstructionOrder BeginOrderedConstruction(PlayerId owner, EntityId farmer, Facility facility);
    Decision Train(PlayerId player, EntityId building, UnitType troop);
    Decision Research(PlayerId player, EntityId building, Technology upgrade);
    bool CanCommand(PlayerId player, EntityId unit) const;

    // Trusted world events, never invoked from raw client input.
    bool DeliverToMainBase(const Resources& cargo);
    bool ReportUnitDied(EntityId unit);
    bool ReportFriendlyBuildingDestroyed(EntityId building);
    bool ReportEnemyBaseDestroyed();
    bool AdvanceOneSecond();

    Phase GetPhase() const { return CurrentPhase; }
    std::int32_t GetRequiredPlayers() const { return RequiredPlayers; }
    std::int32_t GetElapsedSeconds() const { return ElapsedSeconds; }
    const Resources& GetAvailableResources() const { return Stockpile; }
    Resources GetStarterReserve() const;
    const std::map<PlayerId, PlayerState>& GetPlayers() const { return Players; }
    const std::map<EntityId, UnitState>& GetUnits() const { return Units; }
    const std::map<EntityId, BuildingState>& GetBuildings() const { return Buildings; }
    const std::set<Technology>& GetTeamResearch() const { return TeamResearch; }
    std::int32_t PopulationUsed(PlayerId player) const;
    std::int32_t FarmerCarryCapacity() const;
    UnitBonuses GetUnitBonuses(EntityId unit) const;
    std::int32_t UnitArmorBonus(EntityId unit) const;

private:
    void StartIfReady();
    Decision CheckActivePlayer(PlayerId player) const;
    bool Spend(const Resources& cost);
    EntityId SpawnUnit(PlayerId player, UnitType type, EntityId spawnBuilding = 0);

    Phase CurrentPhase = Phase::Lobby;
    std::int32_t RequiredPlayers;
    std::int32_t ElapsedSeconds = 0;
    PlayerId NextPlayer = 1;
    EntityId NextEntity = 1;
    Resources Stockpile;
    std::map<PlayerId, PlayerState> Players;
    std::map<EntityId, UnitState> Units;
    std::map<EntityId, BuildingState> Buildings;
    std::set<Technology> TeamResearch;
};
}
