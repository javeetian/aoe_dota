#pragma once

#include "Rules/MatchRules.h"

#include <array>

namespace empire::rules::catalog
{
struct FacilityDefinition
{
    Facility Type;
    Resources Cost;
    std::int32_t Seconds;
};

struct UnitDefinition
{
    UnitType Type;
    Facility FacilityType;
    Resources Cost;
    std::int32_t Seconds;
};

struct TechnologyDefinition
{
    Technology Type;
    Facility FacilityType;
    UnitType RequiredTroop; // None means team-wide.
    Resources Cost;
    std::int32_t Seconds;
};

inline constexpr std::array Facilities{
    FacilityDefinition{Facility::Barracks,     {0, 100,  0}, 35},
    FacilityDefinition{Facility::ArcheryRange, {0, 100,  0}, 35},
    FacilityDefinition{Facility::Stable,       {0, 120,  0}, 40},
    FacilityDefinition{Facility::Workshop,     {0, 120, 40}, 45},
    FacilityDefinition{Facility::Castle,       {0, 140, 30}, 50},
};
static_assert(Facilities.size() == MaxPlayers);

inline constexpr std::array Troops{
    UnitDefinition{UnitType::Swordsman, Facility::Barracks,     {40,  0, 20}, 14},
    UnitDefinition{UnitType::Spearman,  Facility::Barracks,     {40, 20,  0}, 14},
    UnitDefinition{UnitType::Archer,    Facility::ArcheryRange, { 0, 35, 20}, 14},
    UnitDefinition{UnitType::Knight,    Facility::Stable,       {75,  0, 35}, 22},
    UnitDefinition{UnitType::Ram,       Facility::Workshop,     { 0, 65, 30}, 24},
    UnitDefinition{UnitType::Guard,     Facility::Castle,       {55,  0, 30}, 21},
};

inline constexpr std::array Technologies{
    TechnologyDefinition{Technology::CarryCapacity, Facility::MainBase, UnitType::None,      {60, 0, 25}, 35},
    TechnologyDefinition{Technology::SwordArmor,     Facility::Barracks, UnitType::Swordsman, {35, 0, 30}, 30},
};

inline constexpr Resources StartingStockpile{25, 50, 0};
inline constexpr std::int32_t StockpileLimit = 1'000'000;
inline constexpr std::int32_t PopulationLimit = 12;
inline constexpr std::int32_t RespawnSeconds = 20;
inline constexpr std::int32_t BaseCarryCapacity = 10;
inline constexpr std::int32_t CarryCapacityUpgrade = 5;
inline constexpr std::int32_t SwordArmorUpgrade = 1;

template <typename Definition, std::size_t Size, typename Kind>
constexpr const Definition* Find(const std::array<Definition, Size>& definitions, Kind kind)
{
    for (const auto& definition : definitions)
    {
        if (definition.Type == kind)
        {
            return &definition;
        }
    }
    return nullptr;
}

constexpr bool CatalogIsConsistent()
{
    for (const auto& troop : Troops)
    {
        if (!Find(Facilities, troop.FacilityType))
        {
            return false;
        }
    }
    for (const auto& upgrade : Technologies)
    {
        if (upgrade.RequiredTroop == UnitType::None)
        {
            if (upgrade.FacilityType != Facility::MainBase)
            {
                return false;
            }
        }
        else
        {
            const auto* troop = Find(Troops, upgrade.RequiredTroop);
            if (!troop || troop->FacilityType != upgrade.FacilityType)
            {
                return false;
            }
        }
    }
    return true;
}

static_assert(CatalogIsConsistent());
}
