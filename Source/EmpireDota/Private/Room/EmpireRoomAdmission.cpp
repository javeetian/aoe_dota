#include "EmpireGameMode.h"

#include "Algo/AnyOf.h"
#include "EmpireGameState.h"
#include "EmpirePlayerController.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "GameFramework/GameSession.h"
#include "HAL/PlatformTime.h"

#include <algorithm>

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include <bcrypt.h>
#endif

namespace
{
using empire::rules::Phase;

bool SameCredential(const FGuid& A, const FGuid& B)
{
    return ((A.A ^ B.A) | (A.B ^ B.B) | (A.C ^ B.C) | (A.D ^ B.D)) == 0;
}

bool NewCredential(FGuid& Credential)
{
#if PLATFORM_WINDOWS
    // A fixed-width CSPRNG capability, sent only in owning-controller RPCs.
    uint32 Random[4]{};
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(Random), sizeof(Random),
        BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0)
    {
        Credential = FGuid(Random[0], Random[1], Random[2], Random[3]);
        return Credential.IsValid();
    }
#endif
    return false;
}
}

void AEmpireGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
    FString& ErrorMessage)
{
    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
    if (!bManagedRoom)
    {
        return;
    }
    if (bRoomClosed)
    {
        ErrorMessage = EmpireRoom::Describe(EEmpireRoomNotice::HostClosed);
        return;
    }

    // When every slot is live no request can succeed. A reserved but offline
    // seat, however, must get to the owning RPC even in a full or locked match.
    const auto& Players = Rules.GetPlayers();
    if (Players.size() >= static_cast<size_t>(Rules.GetRequiredPlayers()) &&
        std::all_of(Players.begin(), Players.end(), [](const auto& Entry) { return Entry.second.Connected; }))
    {
        ErrorMessage = EmpireRoom::Describe(Rules.GetPhase() == Phase::Lobby
            ? EEmpireRoomNotice::Full : EEmpireRoomNotice::Locked);
    }
}

void AEmpireGameMode::HandleRoomAdmission(AEmpirePlayerController& Player, const FGuid& Credential)
{
    double Deadline = 0.0;
    // One fixed-size attempt on a logged-in, still-unbound controller.
    if (!bManagedRoom || Player.GetMatchPlayerId() != 0 ||
        !PendingAdmissions.RemoveAndCopyValue(&Player, Deadline))
    {
        return;
    }
    if (bRoomClosed || FPlatformTime::Seconds() > Deadline)
    {
        RejectRoomAdmission(Player, bRoomClosed ? EEmpireRoomNotice::HostClosed : EEmpireRoomNotice::Unavailable);
        return;
    }

    int32 Id = 0;
    FGuid GrantedCredential = Credential;
    if (Credential.IsValid())
    {
        for (const auto& Seat : SeatCredentials)
        {
            if (SameCredential(Seat.Value, Credential))
            {
                Id = Seat.Key;
            }
        }
        if (Id == 0 || !Rules.Reconnect(Id))
        {
            RejectRoomAdmission(Player, EEmpireRoomNotice::ReconnectRejected);
            return;
        }
    }
    else
    {
        if (Rules.GetPhase() != Phase::Lobby)
        {
            RejectRoomAdmission(Player, EEmpireRoomNotice::Locked);
            return;
        }
        if (Rules.GetPlayers().size() >= static_cast<size_t>(Rules.GetRequiredPlayers()))
        {
            RejectRoomAdmission(Player, EEmpireRoomNotice::Full);
            return;
        }
        if (!NewCredential(GrantedCredential) ||
            Algo::AnyOf(SeatCredentials, [&GrantedCredential](const auto& Seat)
                { return SameCredential(Seat.Value, GrantedCredential); }))
        {
            RejectRoomAdmission(Player, EEmpireRoomNotice::Unavailable);
            return;
        }
        Id = Rules.Connect();
        check(Id != 0);
        SeatCredentials.Add(Id, GrantedCredential);
    }

    Player.MatchPlayerId = Id;
    Player.ClientRoomSeatGranted(GrantedCredential);
    Player.ForceNetUpdate();
    PublishSnapshot();
}

void AEmpireGameMode::RejectRoomAdmission(AEmpirePlayerController& Player, EEmpireRoomNotice Notice)
{
    Player.ClientRoomNotice(Notice);
    if (auto* Connection = Player.GetNetConnection())
    {
        Connection->FlushNet();
    }
    if (GameSession)
    {
        GameSession->KickPlayer(&Player, FText::FromString(EmpireRoom::Describe(Notice)));
    }
}

void AEmpireGameMode::ExpirePendingAdmissions()
{
    const double Now = FPlatformTime::Seconds();
    TArray<TWeakObjectPtr<AEmpirePlayerController>, TInlineAllocator<5>> Expired;
    for (auto It = PendingAdmissions.CreateIterator(); It; ++It)
    {
        if (!It.Key().IsValid() || Now > It.Value())
        {
            Expired.Add(It.Key());
            It.RemoveCurrent();
        }
    }
    for (const auto& Entry : Expired)
    {
        if (auto* Player = Entry.Get())
        {
            RejectRoomAdmission(*Player, EEmpireRoomNotice::Unavailable);
        }
    }
    if (PendingAdmissions.IsEmpty())
    {
        GetWorldTimerManager().ClearTimer(AdmissionClock);
    }
}

bool AEmpireGameMode::IsRoomHost(const AEmpirePlayerController& Player) const
{
    return bManagedRoom && !bRoomClosed && FindPlayerId(&Player) != 0 && Player.IsLocalController();
}

void AEmpireGameMode::HandleReturnToRoom(const AEmpirePlayerController& Player, int32 FinishedRound)
{
    const auto Current = Rules.GetPhase();
    if (!IsRoomHost(Player) || FinishedRound != RoundNumber || (Current != Phase::Victory && Current != Phase::Defeat)
        || !RebuildWorldForRound() || !Rules.ResetRound())
    {
        return;
    }

    GetWorldTimerManager().ClearTimer(RuleClock);
    ForgetRemovedCredentials();
    ++RoundNumber;
    if (auto* State = GetGameState<AEmpireGameState>())
    {
        State->ClearTeamSignalsFromAuthority();
    }
    PublishSnapshot();
}

void AEmpireGameMode::HandleReleaseReservations(const AEmpirePlayerController& Player)
{
    if (IsRoomHost(Player) && Rules.ReleaseLobbyReservations())
    {
        ForgetRemovedCredentials();
        PublishSnapshot();
    }
}

void AEmpireGameMode::ForgetRemovedCredentials()
{
    for (auto It = SeatCredentials.CreateIterator(); It; ++It)
    {
        if (!Rules.GetPlayers().contains(It.Key()))
        {
            It.RemoveCurrent();
        }
    }
}

void AEmpireGameMode::CloseHostedRoom(const AEmpirePlayerController& Host)
{
    if (!IsRoomHost(Host))
    {
        return;
    }
    bRoomClosed = true;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        if (auto* Guest = Cast<AEmpirePlayerController>(It->Get()); Guest && Guest != &Host)
        {
            Guest->ClientRoomNotice(EEmpireRoomNotice::HostClosed);
            if (auto* Connection = Guest->GetNetConnection())
            {
                Connection->FlushNet();
            }
        }
    }
}
