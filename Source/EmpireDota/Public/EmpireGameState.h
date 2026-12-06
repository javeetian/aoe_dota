#pragma once

#include "CoreMinimal.h"
#include "EmpireMatchTypes.h"
#include "GameFramework/GameStateBase.h"
#include "EmpireGameState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FEmpireMatchChanged);

UENUM()
enum class EEmpireTeamSignalKind : uint8
{
    Rally, MainBaseUnderAttack, RaidApproaching
};

USTRUCT()
struct FEmpireTeamSignal
{
    GENERATED_BODY()

    UPROPERTY() EEmpireTeamSignalKind Kind = EEmpireTeamSignalKind::Rally;
    UPROPERTY() int32 SenderId = 0;
    UPROPERTY() FVector Location = FVector::ZeroVector;
    UPROPERTY() int32 PublishedSecond = 0;
    UPROPERTY() int32 ExpiresAtSecond = 0;

    bool IsActive(int32 MatchSecond) const { return MatchSecond < ExpiresAtSecond; }
};

USTRUCT()
struct FEmpireSeatRoundStats
{
    GENERATED_BODY()

    UPROPERTY() int32 PlayerId = 0;
    UPROPERTY() int32 FirstMilitarySecond = INDEX_NONE;
    UPROPERTY() int32 MilitaryProduced = 0;
    UPROPERTY() FEmpireResources Delivered;
};

USTRUCT()
struct FEmpireRoundStats
{
    GENERATED_BODY()

    UPROPERTY() int32 RoundNumber = 0;
    UPROPERTY() TArray<FEmpireSeatRoundStats> Seats;

    const FEmpireSeatRoundStats* FindSeat(int32 PlayerId) const
    {
        return Seats.FindByPredicate([PlayerId](const FEmpireSeatRoundStats& Seat) { return Seat.PlayerId == PlayerId; });
    }
};

UCLASS()
class EMPIREDOTA_API AEmpireGameState : public AGameStateBase
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintAssignable, Category = "Empire Dota")
    FEmpireMatchChanged OnMatchChanged;

    UPROPERTY(ReplicatedUsing = OnRep_Snapshot, BlueprintReadOnly, Category = "Empire Dota")
    FEmpireMatchSnapshot Snapshot;

    void PublishFromAuthority(FEmpireMatchSnapshot NextSnapshot);
    void RecordMilitarySpawnFromAuthority(const FEmpireUnitView& Unit);
    void RecordDeliveryFromAuthority(int32 PlayerId, const FEmpireResources& Cargo);
    const FEmpireRoundStats* GetRoundStats() const
    {
        return RoundStats.RoundNumber == Snapshot.RoundNumber ? &RoundStats : nullptr;
    }
    void ClearTeamSignalsFromAuthority();
    void PublishTeamSignalFromAuthority(EEmpireTeamSignalKind Kind, int32 SenderId, const FVector& Location, int32 LifetimeSeconds);
    const FEmpireTeamSignal* FindTeamSignal(EEmpireTeamSignalKind Kind, int32 SenderId) const;
    const TArray<FEmpireTeamSignal>& GetTeamSignals() const { return TeamSignals; }
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    // At most one rally per seat and one of each server-owned alert. The match clock expires them on all peers.
    UPROPERTY(Replicated)
    TArray<FEmpireTeamSignal> TeamSignals;

    UPROPERTY(Replicated)
    FEmpireRoundStats RoundStats;

    FEmpireSeatRoundStats* FindActiveSeatStats(int32 PlayerId);
    // Recreating a missing world actor for a rule unit is not another completed training.
    TSet<int32> CountedMilitaryUnits;

    UFUNCTION()
    void OnRep_Snapshot();
};
