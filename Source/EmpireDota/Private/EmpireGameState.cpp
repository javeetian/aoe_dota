#include "EmpireGameState.h"

#include "Net/UnrealNetwork.h"

void AEmpireGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AEmpireGameState, Snapshot);
    DOREPLIFETIME(AEmpireGameState, TeamSignals);
}

void AEmpireGameState::PublishFromAuthority(FEmpireMatchSnapshot NextSnapshot)
{
    if (!HasAuthority())
    {
        return;
    }

    Snapshot = MoveTemp(NextSnapshot);
    ForceNetUpdate();
    OnRep_Snapshot();
}

void AEmpireGameState::ClearTeamSignalsFromAuthority()
{
    if (HasAuthority())
    {
        TeamSignals.Reset();
        ForceNetUpdate();
    }
}

void AEmpireGameState::PublishTeamSignalFromAuthority(
    EEmpireTeamSignalKind Kind, int32 SenderId, const FVector& Location, int32 LifetimeSeconds)
{
    if (!HasAuthority() || Snapshot.Phase != EEmpireMatchPhase::InProgress)
    {
        return;
    }

    const int32 Index = TeamSignals.IndexOfByPredicate([Kind, SenderId](const FEmpireTeamSignal& Signal)
    {
        return Signal.Kind == Kind && Signal.SenderId == SenderId;
    });
    if (Index != INDEX_NONE)
    {
        TeamSignals.RemoveAt(Index);
    }
    // Keep publication order: several players may send a rally in the same match second.
    FEmpireTeamSignal& Signal = TeamSignals.AddDefaulted_GetRef();
    Signal.Kind = Kind;
    Signal.SenderId = SenderId;
    Signal.Location = Location;
    Signal.PublishedSecond = Snapshot.ElapsedSeconds;
    Signal.ExpiresAtSecond = Snapshot.ElapsedSeconds + LifetimeSeconds;
    ForceNetUpdate();
}

const FEmpireTeamSignal* AEmpireGameState::FindTeamSignal(EEmpireTeamSignalKind Kind, int32 SenderId) const
{
    return TeamSignals.FindByPredicate([Kind, SenderId](const FEmpireTeamSignal& Signal)
    {
        return Signal.Kind == Kind && Signal.SenderId == SenderId;
    });
}

void AEmpireGameState::OnRep_Snapshot()
{
    OnMatchChanged.Broadcast();
}
