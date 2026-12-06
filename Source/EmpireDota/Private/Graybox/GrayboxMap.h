#pragma once

#include "Graybox/EmpireGrayboxTypes.h"

namespace EmpireGraybox
{
inline constexpr int32 HalfWidth = 13;
inline constexpr int32 HalfHeight = 8;
inline constexpr double CellSize = 180.0;
inline constexpr int32 MaxSelection = 13;
inline constexpr int32 FirstRaidSecond = 110;
inline constexpr int32 RaidInterval = 55;
inline const FIntPoint Home{-10, 0};
inline const FIntPoint Enemy{10, 0};
inline const FIntPoint Outpost{4, 0};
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
};

inline const FResourceSite Resources[]{
    {{-10, -4}, EEmpireResourceKind::Food, 540},
    {{-8, -4}, EEmpireResourceKind::Wood, 860},
    {{-10, 4}, EEmpireResourceKind::Gold, 430},
    {{3, -2}, EEmpireResourceKind::Gold, 1350},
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
    default: return {60, 7, 7, 1, 375, 0.95f}; // Enemy militia.
    }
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
