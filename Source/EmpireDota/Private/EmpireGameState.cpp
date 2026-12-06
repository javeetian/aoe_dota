#include "EmpireGameState.h"

#include "Net/UnrealNetwork.h"

void AEmpireGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AEmpireGameState, Snapshot);
    DOREPLIFETIME(AEmpireGameState, TeamSignals);
    DOREPLIFETIME(AEmpireGameState, RoundStats);
}

void AEmpireGameState::PublishFromAuthority(FEmpireMatchSnapshot NextSnapshot)
{
    if (!HasAuthority())
    {
        return;
    }

    if (RoundStats.RoundNumber != NextSnapshot.RoundNumber)
    {
        RoundStats = FEmpireRoundStats{};
        RoundStats.RoundNumber = NextSnapshot.RoundNumber;
        CountedMilitaryUnits.Reset();
    }
    if (NextSnapshot.Phase == EEmpireMatchPhase::InProgress && RoundStats.Seats.IsEmpty())
    {
        for (const auto& Seat : NextSnapshot.Players)
        {
            RoundStats.Seats.AddDefaulted_GetRef().PlayerId = Seat.PlayerId;
        }
    }
    Snapshot = MoveTemp(NextSnapshot);
    ForceNetUpdate();
    OnRep_Snapshot();
}

FEmpireSeatRoundStats* AEmpireGameState::FindActiveSeatStats(int32 PlayerId)
{
    return HasAuthority() && Snapshot.Phase == EEmpireMatchPhase::InProgress
        ? RoundStats.Seats.FindByPredicate([PlayerId](const FEmpireSeatRoundStats& Seat) { return Seat.PlayerId == PlayerId; })
        : nullptr;
}

void AEmpireGameState::RecordMilitarySpawnFromAuthority(const FEmpireUnitView& Unit)
{
    if (Unit.SpawnBuildingId <= 0 || Unit.Type == EEmpireUnitType::Farmer || CountedMilitaryUnits.Contains(Unit.UnitId))
    {
        return;
    }
    if (auto* Seat = FindActiveSeatStats(Unit.OwnerId))
    {
        CountedMilitaryUnits.Add(Unit.UnitId);
        if (Seat->MilitaryProduced++ == 0)
        {
            Seat->FirstMilitarySecond = Snapshot.ElapsedSeconds;
        }
        ForceNetUpdate();
    }
}

void AEmpireGameState::RecordDeliveryFromAuthority(int32 PlayerId, const FEmpireResources& Cargo)
{
    // Called after the stockpile accepts the delivery, including work by a disconnected seat.
    if (auto* Seat = FindActiveSeatStats(PlayerId))
    {
        Seat->Delivered.Food += Cargo.Food;
        Seat->Delivered.Wood += Cargo.Wood;
        Seat->Delivered.Gold += Cargo.Gold;
        ForceNetUpdate();
    }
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
