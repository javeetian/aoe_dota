#pragma once

#include "Graybox/EmpireGrayboxTypes.h"

namespace EmpireGraybox
{
inline constexpr int32 HalfWidth = 13;
inline constexpr int32 HalfHeight = 8;
inline constexpr double CellSize = 180.0;
inline constexpr int32 MaxSelection = 13;
inline constexpr int32 EscortRadius = 2;
inline constexpr int32 MaxEscortDamage = 8;

struct FScenario
{
    int32 FirstRaidSecond;
    int32 WarningLead;
    int32 RaidInterval;
    int32 EnemyBaseHealth;
    int32 OutpostHealth;
    int32 OutpostDamage;
    int32 OutpostReach;
};

inline constexpr FScenario RapidScenario{110, 15, 55, 192, 72, 7, 3};
inline constexpr FScenario FiveSeatScenario{300, 30, 95, 520, 190, 18, 4};

inline const FScenario& ScenarioFor(bool bFiveSeat)
{
    return bFiveSeat ? FiveSeatScenario : RapidScenario;
}

inline const FIntPoint Home{-10, 0};
inline const FIntPoint Enemy{10, 0};
inline const FIntPoint Outpost{4, 0};
inline const FIntPoint RaidApproach{-2, 0};
inline const FIntPoint Directions[]{{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
inline const FIntPoint FarmSpawns[]{{-11, 0}, {-9, 0}, {-10, -1}, {-10, 1}, {-9, 1}};
inline const FIntPoint Plots[]{
    {-8, -1}, {-8, 1}, {-6, -3}, {-6, 3}, {-11, -2}, {-11, 2}, {-5, -4}, {-5, 4}
};

struct FResourceSite
{
    FIntPoint Cell;
    EEmpireResourceKind Type;
    int32 Quantity;
    FIntPoint FiveSeatCell;
    int32 FiveSeatQuantity;
};

inline const FResourceSite Resources[]{
    {{-10, -4}, EEmpireResourceKind::Food, 540, {-10, -4}, 900},
    {{-8, -4}, EEmpireResourceKind::Wood, 860, {-8, -4}, 1350},
    {{-10, 4}, EEmpireResourceKind::Gold, 430, {-10, 4}, 600},
    {{3, -2}, EEmpireResourceKind::Gold, 1350, {5, -2}, 1600},
};

struct FUnitStyle
{
    int32 Health;
    int32 Damage;
    int32 BuildingDamage;
    int32 Reach;
    double Speed;
    float AttackInterval;
};

inline FUnitStyle UnitStyle(EEmpireUnitType Type)
{
    switch (Type)
    {
    case EEmpireUnitType::Farmer: return {65, 0, 0, 1, 460, 1.0f};
    case EEmpireUnitType::Swordsman: return {130, 23, 24, 1, 490, 0.8f};
    case EEmpireUnitType::Spearman: return {115, 20, 19, 1, 490, 0.8f};
    case EEmpireUnitType::Archer: return {96, 18, 14, 3, 505, 0.85f};
    case EEmpireUnitType::Knight: return {145, 30, 22, 1, 710, 0.9f};
    case EEmpireUnitType::Ram: return {175, 9, 52, 1, 365, 1.05f};
    case EEmpireUnitType::Guard: return {190, 18, 18, 1, 440, 0.9f};
    default: return {60, 7, 7, 1, 375, 0.95f};
    }
}

inline bool IsMountedUnit(const FEmpirePieceState& State)
{
    return (State.Kind == EEmpirePieceKind::EnemyUnit && State.EnemyRole == EEmpireEnemyRole::Cavalry) ||
        (State.Kind == EEmpirePieceKind::FriendlyUnit && State.Unit == EEmpireUnitType::Knight);
}

inline FUnitStyle CombatStyle(const FEmpirePieceState& State)
{
    switch (State.EnemyRole)
    {
    case EEmpireEnemyRole::Militia: return {60, 7, 7, 1, 375, 0.95f};
    case EEmpireEnemyRole::Cavalry: return {96, 20, 10, 1, 660, 0.9f};
    case EEmpireEnemyRole::Archer: return {70, 18, 6, 4, 360, 1.05f};
    default: return UnitStyle(State.Unit);
    }
}

inline double EyeHeight(EEmpireUnitType Type)
{
    switch (Type)
    {
    case EEmpireUnitType::Knight: return 111.0;
    case EEmpireUnitType::Ram: return 84.0;
    default: return 85.0;
    }
}

inline int32 AttackDamage(const FEmpirePieceState& Attacker, const FEmpirePieceState& Defender)
{
    const auto Style = CombatStyle(Attacker);
    if (Defender.Kind != EEmpirePieceKind::EnemyUnit && Defender.Kind != EEmpirePieceKind::FriendlyUnit)
    {
        return Style.BuildingDamage;
    }
    const bool bCounter = Attacker.Unit == EEmpireUnitType::Spearman && IsMountedUnit(Defender);
    return Style.Damage + (bCounter ? 28 : 0);
}

inline bool InBounds(FIntPoint Cell)
{
    return Cell.X >= -HalfWidth && Cell.X <= HalfWidth && Cell.Y >= -HalfHeight && Cell.Y <= HalfHeight;
}

inline bool IsRidge(FIntPoint Cell)
{
    return Cell.X == 0 && FMath::Abs(Cell.Y) > 1 && Cell.Y != -7 && Cell.Y != -6;
}

inline FVector ToWorld(FIntPoint Cell)
{
    return FVector(Cell.X * CellSize, Cell.Y * CellSize, 0);
}

inline FIntPoint ToCell(const FVector& Position)
{
    return FIntPoint(FMath::RoundToInt(Position.X / CellSize), FMath::RoundToInt(Position.Y / CellSize));
}

inline int32 Distance(FIntPoint A, FIntPoint B)
{
    return FMath::Abs(A.X - B.X) + FMath::Abs(A.Y - B.Y);
}

inline bool IsFacility(EEmpireFacility Facility)
{
    return Facility >= EEmpireFacility::Barracks && Facility <= EEmpireFacility::Castle;
}

inline const TCHAR* FacilityName(EEmpireFacility Facility)
{
    switch (Facility)
    {
    case EEmpireFacility::MainBase: return TEXT("Main Base");
    case EEmpireFacility::Barracks: return TEXT("Barracks");
    case EEmpireFacility::ArcheryRange: return TEXT("Archery Range");
    case EEmpireFacility::Stable: return TEXT("Stable");
    case EEmpireFacility::Workshop: return TEXT("Workshop");
    case EEmpireFacility::Castle: return TEXT("Castle");
    default: return TEXT("Unassigned");
    }
}

inline const TCHAR* SeatRoleName(EEmpireFacility Seat)
{
    switch (Seat)
    {
    case EEmpireFacility::Barracks: return TEXT("Infantry");
    case EEmpireFacility::ArcheryRange: return TEXT("Archer");
    case EEmpireFacility::Stable: return TEXT("Knight");
    case EEmpireFacility::Workshop: return TEXT("Ram");
    case EEmpireFacility::Castle: return TEXT("Guard");
    default: return TEXT("Unassigned");
    }
}

inline const TCHAR* NationName(EEmpireNation Nation)
{
    switch (Nation)
    {
    case EEmpireNation::France: return TEXT("France");
    case EEmpireNation::Britain: return TEXT("Britain");
    case EEmpireNation::China: return TEXT("China");
    case EEmpireNation::HolyRoman: return TEXT("Holy Roman Empire");
    case EEmpireNation::Saracen: return TEXT("Saracens");
    default: return TEXT("Unassigned");
    }
}

inline const TCHAR* NationContentFolder(EEmpireNation Nation)
{
    switch (Nation)
    {
    case EEmpireNation::Britain: return TEXT("Britain");
    case EEmpireNation::China: return TEXT("China");
    case EEmpireNation::HolyRoman: return TEXT("Holyroman");
    case EEmpireNation::Saracen: return TEXT("Saracen");
    default: return TEXT("France");
    }
}

inline const TCHAR* NationAssetStem(EEmpireNation Nation)
{
    switch (Nation)
    {
    case EEmpireNation::Britain: return TEXT("britain");
    case EEmpireNation::China: return TEXT("china");
    case EEmpireNation::HolyRoman: return TEXT("holyroman");
    case EEmpireNation::Saracen: return TEXT("saracen");
    default: return TEXT("france");
    }
}

inline const TCHAR* UnitName(EEmpireUnitType Unit)
{
    switch (Unit)
    {
    case EEmpireUnitType::Farmer: return TEXT("Farmer");
    case EEmpireUnitType::Swordsman: return TEXT("Swordsman");
    case EEmpireUnitType::Spearman: return TEXT("Spearman");
    case EEmpireUnitType::Archer: return TEXT("Archer");
    case EEmpireUnitType::Knight: return TEXT("Knight");
    case EEmpireUnitType::Ram: return TEXT("Ram");
    case EEmpireUnitType::Guard: return TEXT("Guard");
    default: return TEXT("Unassigned");
    }
}

inline const TCHAR* EnemyName(EEmpireEnemyRole Role)
{
    switch (Role)
    {
    case EEmpireEnemyRole::Cavalry: return TEXT("Mounted Raider");
    case EEmpireEnemyRole::Archer: return TEXT("Enemy Archer");
    default: return TEXT("Militia");
    }
}

inline const TCHAR* ResourceName(EEmpireResourceKind Resource)
{
    switch (Resource)
    {
    case EEmpireResourceKind::Food: return TEXT("Food");
    case EEmpireResourceKind::Wood: return TEXT("Wood");
    case EEmpireResourceKind::Gold: return TEXT("Gold");
    default: return TEXT("Resource");
    }
}
}
