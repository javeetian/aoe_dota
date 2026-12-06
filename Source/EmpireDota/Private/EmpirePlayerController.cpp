#include "EmpirePlayerController.h"

#include "EmpireGameMode.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Room/EmpireRoomSubsystem.h"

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

void AEmpirePlayerController::ClientRequestRoomAdmission_Implementation()
{
    const auto* Room = GetGameInstance()->GetSubsystem<UEmpireRoomSubsystem>();
    ServerRequestRoomAdmission(Room ? Room->CredentialFor(*this) : FGuid{});
}

void AEmpirePlayerController::ServerRequestRoomAdmission_Implementation(FGuid Credential)
{
    if (auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGameMode>())
    {
        Mode->HandleRoomAdmission(*this, Credential);
    }
}

void AEmpirePlayerController::ClientRoomSeatGranted_Implementation(FGuid Credential)
{
    if (auto* Room = GetGameInstance()->GetSubsystem<UEmpireRoomSubsystem>())
    {
        Room->RememberSeat(*this, Credential);
    }
}

void AEmpirePlayerController::ClientRoomNotice_Implementation(EEmpireRoomNotice Notice)
{
    if (auto* Room = GetGameInstance()->GetSubsystem<UEmpireRoomSubsystem>())
    {
        Room->ReceiveRoomNotice(Notice);
    }
}

void AEmpirePlayerController::ServerReturnToRoom_Implementation(int32 FinishedRound)
{
    if (auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGameMode>())
    {
        Mode->HandleReturnToRoom(*this, FinishedRound);
    }
}

void AEmpirePlayerController::ServerReleaseRoomReservations_Implementation()
{
    if (auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGameMode>())
    {
        Mode->HandleReleaseReservations(*this);
    }
}
