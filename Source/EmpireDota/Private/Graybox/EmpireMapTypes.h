#pragma once

#include "CoreMinimal.h"
#include "Graybox/EmpireGrayboxTypes.h"

struct FEmpireMapScenario
{
    int32 FirstRaidSecond = 110;
    int32 WarningLead = 15;
    int32 RaidInterval = 55;
    int32 EnemyBaseHealth = 192;
    int32 OutpostHealth = 72;
    int32 OutpostDamage = 7;
    int32 OutpostReach = 3;
};

struct FEmpireMapResource
{
    FIntPoint Cell = FIntPoint::ZeroValue;
    EEmpireResourceKind Type = EEmpireResourceKind::None;
    int32 Quantity = 0;
    FIntPoint FiveSeatCell = FIntPoint::ZeroValue;
    int32 FiveSeatQuantity = 0;
};

struct FEmpireMapGarrison
{
    FIntPoint Cell = FIntPoint::ZeroValue;
    EEmpireEnemyRole Role = EEmpireEnemyRole::Militia;
};

// Data-driven board recipe. V1 keeps the same grid half-size as GrayboxMap (27x17).
struct FEmpireMapDefinition
{
    FString Id = TEXT("stonepass");
    FString DisplayName = TEXT("Stonepass");
    FString Author = TEXT("Empire Dota");
    FString SourcePath;
    bool bFromMod = false;

    int32 HalfWidth = 13;
    int32 HalfHeight = 8;
    double CellSize = 180.0;
    int32 FriendlyBaseHealth = 300;

    FIntPoint Home{-10, 0};
    FIntPoint Enemy{10, 0};
    FIntPoint Outpost{4, 0};
    FIntPoint RaidApproach{-2, 0};

    TArray<FIntPoint> RidgeCells;
    TArray<FIntPoint> ExtraBlocked;
    TArray<FIntPoint> FarmSpawns;
    TArray<FIntPoint> Plots;
    TArray<FEmpireMapResource> Resources;
    TArray<FEmpireMapGarrison> Garrison;
    TArray<FEmpireMapGarrison> GarrisonFiveSeat;

    FEmpireMapScenario Rapid;
    FEmpireMapScenario FiveSeat;

    bool IsRidge(FIntPoint Cell) const { return RidgeCells.Contains(Cell); }

    bool InBounds(FIntPoint Cell) const
    {
        return Cell.X >= -HalfWidth && Cell.X <= HalfWidth && Cell.Y >= -HalfHeight && Cell.Y <= HalfHeight;
    }
};

FEmpireMapDefinition MakeBuiltinStonepassMap();
