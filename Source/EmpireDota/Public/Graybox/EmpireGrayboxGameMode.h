#pragma once

#include "EmpireGameMode.h"
#include "EmpireGrayboxGameMode.generated.h"

class AEmpireGrayboxArena;

UCLASS()
class EMPIREDOTA_API AEmpireGrayboxGameMode : public AEmpireGameMode
{
    GENERATED_BODY()

public:
    AEmpireGrayboxGameMode();
    void InitGame(const FString& MapName, const FString& Options, FString& Error) override;
    void StartPlay() override;

    AEmpireGrayboxArena* GetArena() const { return Arena; }
    bool UsesFiveSeatScenario() const { return bFiveSeatScenario; }
    const FString& GetSelectedMapId() const { return SelectedMapId; }

protected:
    bool RebuildWorldForRound() override;

private:
    UPROPERTY() TObjectPtr<AEmpireGrayboxArena> Arena;
    FString SelectedMapId = TEXT("stonepass");
    bool bFiveSeatScenario = false;
};
