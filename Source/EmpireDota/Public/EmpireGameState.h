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
    void ClearTeamSignalsFromAuthority();
    void PublishTeamSignalFromAuthority(EEmpireTeamSignalKind Kind, int32 SenderId, const FVector& Location, int32 LifetimeSeconds);
    const FEmpireTeamSignal* FindTeamSignal(EEmpireTeamSignalKind Kind, int32 SenderId) const;
    const TArray<FEmpireTeamSignal>& GetTeamSignals() const { return TeamSignals; }
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    // At most one rally per seat and one of each server-owned alert. The match clock expires them on all peers.
    UPROPERTY(Replicated)
    TArray<FEmpireTeamSignal> TeamSignals;

    UFUNCTION()
    void OnRep_Snapshot();
};
