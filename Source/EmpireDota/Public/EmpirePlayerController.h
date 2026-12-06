#pragma once

#include "CoreMinimal.h"
#include "EmpireMatchTypes.h"
#include "GameFramework/PlayerController.h"
#include "Room/EmpireRoomTypes.h"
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

    UFUNCTION(Server, Reliable)
    void ServerReturnToRoom(int32 FinishedRound);

    UFUNCTION(Server, Reliable)
    void ServerReleaseRoomReservations();

    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    friend class AEmpireGameMode;

    UFUNCTION(Client, Reliable)
    void ClientCommandResolved(EEmpireCommandKind Kind, EEmpireCommandResult Result);

    UFUNCTION(Client, Reliable)
    void ClientRequestRoomAdmission();

    UFUNCTION(Server, Reliable)
    void ServerRequestRoomAdmission(FGuid Credential);

    UFUNCTION(Client, Reliable)
    void ClientRoomSeatGranted(FGuid Credential);

    UFUNCTION(Client, Reliable)
    void ClientRoomNotice(EEmpireRoomNotice Notice);

    UPROPERTY(Replicated)
    int32 MatchPlayerId = 0;
};
