#pragma once

#include "CoreMinimal.h"
#include "EmpireMatchTypes.h"
#include "GameFramework/PlayerController.h"
#include "EmpirePlayerController.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
    FEmpireCommandResolved, EEmpireCommandKind, Kind, EEmpireCommandResult, Result);

UCLASS()
class EMPIREDOTA_API AEmpirePlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintAssignable, Category = "Empire Dota")
    FEmpireCommandResolved OnCommandResolved;

    UFUNCTION(BlueprintPure, Category = "Empire Dota")
    int32 GetMatchPlayerId() const { return MatchPlayerId; }

    UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Empire Dota")
    void ServerSubmitCommand(const FEmpireCommand& Command);

    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    friend class AEmpireGameMode;

    UFUNCTION(Client, Reliable)
    void ClientCommandResolved(EEmpireCommandKind Kind, EEmpireCommandResult Result);

    UPROPERTY(Replicated)
    int32 MatchPlayerId = 0;
};
