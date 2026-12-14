#pragma once

#include "CoreMinimal.h"
#include "EmpireMatchTypes.h"
#include "EmpireGrayboxTypes.generated.h"

class AEmpireGrayboxPiece;

UENUM()
enum class EEmpirePieceKind : uint8
{
    None, FriendlyBase, EnemyBase, Plot, Facility, Resource, FriendlyUnit, EnemyUnit, Outpost
};

UENUM()
enum class EEmpireResourceKind : uint8
{
    None, Food, Wood, Gold
};

UENUM()
enum class EEmpireWorldAction : uint8
{
    None, Move, Gather, Deliver, Construct, Attack, Escort
};

// World-only hostile types; they are not player loadouts or rule units.
UENUM()
enum class EEmpireEnemyRole : uint8
{
    None, Militia, Cavalry, Archer
};

USTRUCT()
struct FEmpirePieceState
{
    GENERATED_BODY()

    UPROPERTY() EEmpirePieceKind Kind = EEmpirePieceKind::None;
    UPROPERTY() EEmpireUnitType Unit = EEmpireUnitType::None;
    UPROPERTY() EEmpireFacility Facility = EEmpireFacility::None;
    UPROPERTY() EEmpireNation Nation = EEmpireNation::None;
    UPROPERTY() EEmpireResourceKind Resource = EEmpireResourceKind::None;
    UPROPERTY() int32 RuleId = 0;
    UPROPERTY() int32 PlayerId = 0;
    UPROPERTY() int32 Health = 0;
    UPROPERTY() int32 MaxHealth = 0;
    UPROPERTY() int32 ResourceLeft = 0;
    UPROPERTY() EEmpireResourceKind CarriedResource = EEmpireResourceKind::None;
    UPROPERTY() int32 CarriedAmount = 0;
    UPROPERTY() bool bConstructing = false;
    UPROPERTY() EEmpireEnemyRole EnemyRole = EEmpireEnemyRole::None;
    UPROPERTY() int32 EscortTargetId = 0;
    UPROPERTY() EEmpireWorldAction FarmerAction = EEmpireWorldAction::None;
};

USTRUCT()
struct FEmpireWorldOrder
{
    GENERATED_BODY()

    UPROPERTY() EEmpireWorldAction Action = EEmpireWorldAction::None;
    UPROPERTY() TArray<int32> UnitIds;
    UPROPERTY() TObjectPtr<AEmpireGrayboxPiece> Target = nullptr;
    UPROPERTY() FIntPoint Destination = FIntPoint::ZeroValue;
    UPROPERTY() EEmpireFacility Facility = EEmpireFacility::None;
};
