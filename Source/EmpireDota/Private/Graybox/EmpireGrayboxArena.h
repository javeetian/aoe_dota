#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Graybox/EmpireGrayboxPiece.h"
#include "Graybox/EmpireMapTypes.h"
#include "EmpireGrayboxArena.generated.h"

class AEmpireGrayboxController;
class UInstancedStaticMeshComponent;
class UMaterialInterface;

// Replicates the board recipe and actors; only the authority advances tasks.
UCLASS()
class AEmpireGrayboxArena : public AActor
{
    GENERATED_BODY()

public:
    AEmpireGrayboxArena();
    void DestroyBoard();
    const FEmpireMapDefinition& GetLayout() const { return Layout; }
    EEmpireCommandResult IssueOrder(AEmpireGrayboxController& Player, const FEmpireWorldOrder& Order);
    EEmpireCommandResult PlaceRallyMarker(const AEmpireGrayboxController& Player, FIntPoint Cell);
    EEmpireCommandResult CanEnterDirect(const AEmpireGrayboxController& Player, int32 UnitId) const;
    EEmpireCommandResult AimDirect(AEmpireGrayboxController& Player, int32 UnitId, FVector Aim,
        EEmpireWorldAction& Action);
    void SteerDirect(AEmpireGrayboxController& Player, int32 UnitId, FVector2D Direction);
    void ReleaseDirect(const AEmpireGrayboxController& Player, int32 UnitId);

protected:
    void BeginPlay() override;
    void Tick(float DeltaSeconds) override;

private:
    enum class ETravel { Moving, Arrived, Blocked };

    struct FAgent
    {
        EEmpireWorldAction Action = EEmpireWorldAction::None;
        TWeakObjectPtr<AEmpireGrayboxPiece> Target;
        FIntPoint Destination = FIntPoint::ZeroValue;
        EEmpireFacility BuildType = EEmpireFacility::None;
        FIntPoint PathGoal = FIntPoint::ZeroValue;
        int32 PathReach = 0;
        bool bHasPath = false;
        TArray<FIntPoint> Path;
        int32 NextCell = 0;
        float WorkTime = 0;
        float AttackCooldown = 0;
        float DecisionCooldown = 0;
        bool bRaider = false;
        // Continuous input is temporary; the current tactical order remains separate.
        TWeakObjectPtr<AEmpireGrayboxController> SteeringPlayer;
        FVector2D Steering = FVector2D::ZeroVector;
        double SteeringUntil = 0.0;
    };

    void BuildScenery();
    void SpawnBoardActors();
    AEmpireGrayboxPiece* SpawnPiece(FIntPoint Cell, const FEmpirePieceState& State);
    void Reconcile(const FEmpireMatchSnapshot& View);
    void SpawnEnemy(FIntPoint Cell, EEmpireEnemyRole EnemyRole, bool bRaid);
    FIntPoint SpawnNear(FIntPoint Cell, int32 Choice) const;
    bool IsBusyFarmer(int32 UnitId, const FEmpireMatchSnapshot& View) const;
    bool IsPassable(FIntPoint Cell) const;
    bool HasLine(FIntPoint From, FIntPoint To) const;
    AEmpireGrayboxPiece* DirectBody(int32 UnitId) const;
    bool StepSteering(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta);
    bool FindPath(FIntPoint Start, FIntPoint Target, int32 Reach, TArray<FIntPoint>& Path) const;
    ETravel Travel(AEmpireGrayboxPiece& Piece, FAgent& Agent, FIntPoint Goal, int32 Reach, float Delta);
    void StepAgent(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta);
    void StepGather(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta);
    ETravel DeliverCargo(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta);
    void StepConstruction(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta);
    void StepRaid(int32 MatchSecond);
    void StepEnemy(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta);
    void StepEscort(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta);
    void SetEscortTarget(AEmpireGrayboxPiece& Guard, int32 RuleId);
    void StepAttack(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta);
    EEmpireCommandResult Strike(AEmpireGrayboxPiece& Piece, FAgent& Agent, AEmpireGrayboxPiece& Target);
    void StepOutpost(float Delta);
    AEmpireGrayboxPiece* NearbyFriendly(FIntPoint From, int32 Reach) const;
    AEmpireGrayboxPiece* EnemyTarget(FIntPoint From, EEmpireEnemyRole EnemyRole, const FAgent& Agent) const;
    AEmpireGrayboxPiece* EscortFor(const AEmpireGrayboxPiece& Target) const;
    void Damage(AEmpireGrayboxPiece& Target, int32 Amount, bool bRanged);
    int32 AttackDamageFor(const FEmpirePieceState& Attacker, const FEmpirePieceState& Defender) const;
    double MoveSpeedFor(const FEmpirePieceState& Unit) const;
    int32 DamageAfterArmor(const FEmpirePieceState& Unit, int32 Amount) const;
    int32 EscortDamageFor(const FEmpirePieceState& Guard, int32 Amount) const;
    void NotifyRaidApproaching(int32 Lead);
    void NotifyMainBaseHit(const FVector& Location);
    const FEmpireMatchSnapshot* Snapshot() const;

    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Ground;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Ridge;
    UPROPERTY() TObjectPtr<UMaterialInterface> BasicMaterial;

    TSet<FIntPoint> BlockedCells;
    TArray<TWeakObjectPtr<AEmpireGrayboxPiece>> PlotActors;
    TMap<int32, TWeakObjectPtr<AEmpireGrayboxPiece>> FriendlyUnits;
    TMap<TWeakObjectPtr<AEmpireGrayboxPiece>, FAgent> Agents;
    TWeakObjectPtr<AEmpireGrayboxPiece> MainBase;
    TWeakObjectPtr<AEmpireGrayboxPiece> Sentry;
    FEmpireMapDefinition Layout;
    bool bFiveSeatScenario = false;
    bool bWarnedFirstRaid = false;
    int32 NextRaidSecond = 0;
    float OutpostCooldown = 0;
};
