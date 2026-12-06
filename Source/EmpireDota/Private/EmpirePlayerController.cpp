#include "EmpirePlayerController.h"

#include "EmpireGameMode.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

void AEmpirePlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AEmpirePlayerController, MatchPlayerId);
}

void AEmpirePlayerController::ServerSubmitCommand_Implementation(const FEmpireCommand& Command)
{
    const auto* World = GetWorld();
    auto* Mode = World ? World->GetAuthGameMode<AEmpireGameMode>() : nullptr;
    const auto Result = Mode
        ? Mode->HandlePlayerCommand(*this, Command)
        : EEmpireCommandResult::PlayerUnavailable;
    ClientCommandResolved(Command.Kind, Result);
}

void AEmpirePlayerController::ClientCommandResolved_Implementation(
    EEmpireCommandKind Kind, EEmpireCommandResult Result)
{
    OnCommandResolved.Broadcast(Kind, Result);
}
