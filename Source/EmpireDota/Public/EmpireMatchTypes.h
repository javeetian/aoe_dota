#pragma once

#include "CoreMinimal.h"
#include "EmpireMatchTypes.generated.h"

// Reflected forms of the portable rule IDs. The adapter verifies the correspondence.
UENUM(BlueprintType)
enum class EEmpireFacility : uint8
{
    None, MainBase, Barracks, ArcheryRange, Stable, Workshop, Castle
};

// Visual / roster nation. Seat (Barracks etc.) stays the military role.
UENUM(BlueprintType)
enum class EEmpireNation : uint8
{
    None, France, Britain, China, HolyRoman, Saracen
};

UENUM(BlueprintType)
enum class EEmpireUnitType : uint8
{
    None, Farmer, Swordsman, Spearman, Archer, Knight, Ram, Guard
};

UENUM(BlueprintType)
enum class EEmpireTechnology : uint8
{
    None, CarryCapacity, SwordArmor, SpearMountedDamage, ArcherDamage, KnightSpeed, RamArmor, GuardEscort
};

UENUM(BlueprintType)
enum class EEmpireMatchPhase : uint8
{
    Lobby, InProgress, Victory, Defeat
};

UENUM(BlueprintType)
enum class EEmpireCommandResult : uint8
{
    Accepted, InvalidCommand, WrongPhase, PlayerUnavailable, InvalidLoadout, SeatTaken,
    InvalidTarget, NotOwned, Busy, InsufficientResources, PopulationLimit, ResearchInProgress,
    AlreadyResearched
};

UENUM(BlueprintType)
enum class EEmpireCommandKind : uint8
{
    None, ChooseLoadout, ChooseNation, SetReady, Train, Research
};

USTRUCT(BlueprintType)
struct FEmpireCommand
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite, Category = "Empire Dota") EEmpireCommandKind Kind = EEmpireCommandKind::None;
    UPROPERTY(BlueprintReadWrite, Category = "Empire Dota") EEmpireFacility Seat = EEmpireFacility::None;
    UPROPERTY(BlueprintReadWrite, Category = "Empire Dota") EEmpireNation Nation = EEmpireNation::None;
    UPROPERTY(BlueprintReadWrite, Category = "Empire Dota") EEmpireUnitType Troop = EEmpireUnitType::None;
    UPROPERTY(BlueprintReadWrite, Category = "Empire Dota") EEmpireTechnology Upgrade = EEmpireTechnology::None;
    UPROPERTY(BlueprintReadWrite, Category = "Empire Dota") int32 BuildingId = 0;
    UPROPERTY(BlueprintReadWrite, Category = "Empire Dota") bool bReady = false;
};

USTRUCT(BlueprintType)
struct FEmpireResources
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite, Category = "Empire Dota") int32 Food = 0;
    UPROPERTY(BlueprintReadWrite, Category = "Empire Dota") int32 Wood = 0;
    UPROPERTY(BlueprintReadWrite, Category = "Empire Dota") int32 Gold = 0;
};

USTRUCT(BlueprintType)
struct FEmpirePlayerView
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 PlayerId = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") EEmpireFacility Seat = EEmpireFacility::None;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") EEmpireNation Nation = EEmpireNation::France;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") bool bReady = false;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") bool bConnected = false;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") bool bStarterBuildingSpent = false;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") bool bStarterTroopSpent = false;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 FarmerId = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 FarmerRespawnSeconds = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 PopulationUsed = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") TArray<EEmpireTechnology> CompletedResearch;
};

USTRUCT(BlueprintType)
struct FEmpireTrainingView
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") EEmpireUnitType Troop = EEmpireUnitType::None;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 Seconds = 0;
};

USTRUCT(BlueprintType)
struct FEmpireBuildingView
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 BuildingId = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") EEmpireFacility Type = EEmpireFacility::None;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 BuilderId = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 ConstructionSeconds = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") TArray<FEmpireTrainingView> TrainingJobs;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") EEmpireTechnology Research = EEmpireTechnology::None;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 ResearchSeconds = 0;
};

USTRUCT(BlueprintType)
struct FEmpireUnitView
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 UnitId = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 OwnerId = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") EEmpireUnitType Type = EEmpireUnitType::None;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 ArmorBonus = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 SpawnBuildingId = 0;
};

USTRUCT(BlueprintType)
struct FEmpireMatchSnapshot
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") EEmpireMatchPhase Phase = EEmpireMatchPhase::Lobby;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 RoundNumber = 1;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") bool bFrontMenu = false;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 RequiredPlayers = 5;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 ElapsedSeconds = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") FEmpireResources Available;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") FEmpireResources StarterReserve;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") int32 FarmerCarryCapacity = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") TArray<EEmpireTechnology> CompletedTeamResearch;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") TArray<FEmpirePlayerView> Players;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") TArray<FEmpireBuildingView> Buildings;
    UPROPERTY(BlueprintReadOnly, Category = "Empire Dota") TArray<FEmpireUnitView> Units;
};
