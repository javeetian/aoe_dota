#pragma once

#include "CoreMinimal.h"
#include "EmpireMatchTypes.h"
#include "GameFramework/GameModeBase.h"
#include "Room/EmpireRoomTypes.h"
#include "Rules/MatchRules.h"
#include "TimerManager.h"
#include "EmpireGameMode.generated.h"

class AEmpirePlayerController;

UCLASS()
class EMPIREDOTA_API AEmpireGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    AEmpireGameMode();

    void InitGame(const FString& MapName, const FString& Options, FString& Error) override;
    void InitGameState() override;
    void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
        FString& ErrorMessage) override;
    void PostLogin(APlayerController* NewPlayer) override;
    void Logout(AController* Exiting) override;

    void CloseHostedRoom(const AEmpirePlayerController& Host);

    // The world must confirm placement and worker arrival before calling this.
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Empire Dota|World")
    int32 BeginValidatedConstruction(AEmpirePlayerController* Player, int32 FarmerId, EEmpireFacility Facility,
        EEmpireCommandResult& Result);

    UFUNCTION(BlueprintPure, BlueprintAuthorityOnly, Category = "Empire Dota|World")
    bool CanCommandUnit(const AEmpirePlayerController* Player, int32 UnitId) const;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Empire Dota|World")
    bool ReportResourceDelivered(const FEmpireResources& Cargo);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Empire Dota|World")
    bool ReportUnitDied(int32 UnitId);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Empire Dota|World")
    bool ReportFriendlyBuildingDestroyed(int32 BuildingId);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Empire Dota|World")
    bool ReportEnemyBaseDestroyed();

    // The world already validated the issuing connection when it accepted this order.
    int32 BeginOrderedConstruction(int32 OwnerId, int32 FarmerId, EEmpireFacility Facility,
        EEmpireCommandResult& Result);
    AEmpirePlayerController* FindConnectedController(int32 PlayerId) const;

    // Live bonuses for server simulation; the snapshot is for presentation.
    empire::rules::UnitBonuses GetUnitBonuses(int32 UnitId) const;

protected:
    // A rules-only map can override this to one or two for local iteration.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Empire Dota", meta = (ClampMin = "1", ClampMax = "5"))
    int32 RequiredPlayers = 5;

    bool bManagedRoom = false;
    bool bFrontMenu = false;
    virtual bool RebuildWorldForRound() { return true; }

private:
    friend class AEmpirePlayerController;

    EEmpireCommandResult HandlePlayerCommand(const AEmpirePlayerController& Player, const FEmpireCommand& Command);
    int32 FindPlayerId(const AEmpirePlayerController* Player) const;
    bool IsRoomHost(const AEmpirePlayerController& Player) const;
    void HandleRoomAdmission(AEmpirePlayerController& Player, const FGuid& Credential);
    void HandleReturnToRoom(const AEmpirePlayerController& Player, int32 FinishedRound);
    void HandleReleaseReservations(const AEmpirePlayerController& Player);
    void RejectRoomAdmission(AEmpirePlayerController& Player, EEmpireRoomNotice Notice);
    void ExpirePendingAdmissions();
    void ForgetRemovedCredentials();
    void OnRuleSecond();
    void PublishSnapshot();

    empire::rules::MatchRules Rules;
    FTimerHandle RuleClock;
    FTimerHandle AdmissionClock;
    TMap<TWeakObjectPtr<AEmpirePlayerController>, double> PendingAdmissions;
    TMap<int32, FGuid> SeatCredentials;
    int32 RoundNumber = 1;
    bool bRoomClosed = false;
};
