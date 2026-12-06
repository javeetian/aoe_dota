#pragma once

#include "EmpireGameMode.h"
#include "EmpireSmokeTypes.generated.h"

UCLASS(Transient, NotBlueprintable, HideDropdown)
class AEmpireSmokeGameMode final : public AEmpireGameMode
{
    GENERATED_BODY()

public:
    AEmpireSmokeGameMode() { RequiredPlayers = 2; }
};

UCLASS(Transient)
class UEmpireSmokeCommandProbe final : public UObject
{
    GENERATED_BODY()

public:
    struct FReply
    {
        EEmpireCommandKind Kind;
        EEmpireCommandResult Result;
    };

    TArray<FReply> Replies;

    UFUNCTION()
    void Record(EEmpireCommandKind Kind, EEmpireCommandResult Result)
    {
        Replies.Add({Kind, Result});
    }
};
