#pragma once

#include "Graybox/EmpireGrayboxGameMode.h"
#include "EmpireTwoSeatTestMode.generated.h"

UCLASS()
class AEmpireTwoSeatTestMode : public AEmpireGrayboxGameMode
{
    GENERATED_BODY()

public:
    void InitGame(const FString& MapName, const FString& Options, FString& Error) override
    {
        Super::InitGame(MapName, Options + TEXT("?EmpirePlayers=2"), Error);
    }
};
