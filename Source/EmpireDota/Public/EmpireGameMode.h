#pragma once

#include "CoreMinimal.h"
#include "EmpireMatchTypes.h"
#include "GameFramework/GameModeBase.h"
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
    void PostLogin(APlayerController* NewPlayer) override;
    void Logout(AController* Exiting) override;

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

protected:
    // A rules-only map can override this to one or two for local iteration.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Empire Dota", meta = (ClampMin = "1", ClampMax = "5"))
    int32 RequiredPlayers = 5;

private:
    friend class AEmpirePlayerController;

    EEmpireCommandResult HandlePlayerCommand(const AEmpirePlayerController& Player, const FEmpireCommand& Command);
    int32 FindPlayerId(const AEmpirePlayerController* Player) const;
    void OnRuleSecond();
    void PublishSnapshot();

    empire::rules::MatchRules Rules;
    FTimerHandle RuleClock;
};
