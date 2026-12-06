#include "EmpireGameState.h"

#include "Net/UnrealNetwork.h"

void AEmpireGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AEmpireGameState, Snapshot);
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

void AEmpireGameState::OnRep_Snapshot()
{
    OnMatchChanged.Broadcast();
}
