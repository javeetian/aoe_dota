#pragma once

#include "CoreMinimal.h"
#include "EmpireMatchTypes.h"
#include "GameFramework/GameStateBase.h"
#include "EmpireGameState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FEmpireMatchChanged);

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
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    UFUNCTION()
    void OnRep_Snapshot();
};
