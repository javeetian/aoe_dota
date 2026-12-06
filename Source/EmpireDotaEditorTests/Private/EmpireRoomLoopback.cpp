#if WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "Engine/Engine.h"
#include "EmpireGameState.h"
#include "EmpireSmokeTypes.h"
#include "EmpireTwoSeatTestMode.h"
#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/EmpireGrayboxPiece.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "PlayInEditorDataTypes.h"
#include "Room/EmpireRoomSubsystem.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
const FEmpireMatchSnapshot* RoomView(const UWorld* World)
{
    const auto* State = World ? World->GetGameState<AEmpireGameState>() : nullptr;
    return State ? &State->Snapshot : nullptr;
}

const FEmpirePlayerView* FindSeat(const FEmpireMatchSnapshot& View, int32 Id)
{
    return View.Players.FindByPredicate([Id](const auto& Seat) { return Seat.PlayerId == Id; });
}

AEmpireGrayboxPiece* FindWood(UWorld* World)
{
    for (TActorIterator<AEmpireGrayboxPiece> It(World); It; ++It)
    {
        if (It->GetPiece().Kind == EEmpirePieceKind::Resource && It->GetPiece().Resource == EEmpireResourceKind::Wood)
        {
            return *It;
        }
    }
    return nullptr;
}

bool HasFarmer(UWorld* World, int32 RuleId)
{
    for (TActorIterator<AEmpireGrayboxPiece> It(World); It; ++It)
    {
        const auto& Piece = It->GetPiece();
        if (Piece.RuleId == RuleId && Piece.Kind == EEmpirePieceKind::FriendlyUnit && Piece.Unit == EEmpireUnitType::Farmer)
        {
            return true;
        }
    }
    return false;
}

void ChooseAndReady(AEmpirePlayerController& Player, EEmpireFacility Seat, EEmpireUnitType Troop)
{
    FEmpireCommand Command;
    Command.Kind = EEmpireCommandKind::ChooseLoadout;
    Command.Seat = Seat;
    Command.Troop = Troop;
    Player.ServerSubmitCommand(Command);
    Command.Kind = EEmpireCommandKind::SetReady;
    Command.bReady = true;
    Player.ServerSubmitCommand(Command);
}

class FExerciseRoomLoopback final : public IAutomationLatentCommand
{
public:
    FExerciseRoomLoopback(FAutomationTestBase& InTest, TStrongObjectPtr<ULevelEditorPlaySettings> InSettings)
        : Test(InTest), Settings(MoveTemp(InSettings)), Probe(NewObject<UEmpireSmokeCommandProbe>())
    {
    }

    bool Update() override
    {
        if (Step == EStep::Teardown && !GEditor->IsPlaySessionInProgress())
        {
            return true;
        }
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Room loopback timed out waiting for %s."), Stage));
            return Step == EStep::Teardown ? true : Stop();
        }
        if (Step == EStep::Teardown)
        {
            return false;
        }
        if (Step == EStep::Join)
        {
            return FindPeers();
        }
        auto* HostWorld = HostInstance.IsValid() ? HostInstance->GetWorld() : nullptr;
        auto* GuestWorld = GuestInstance.IsValid() ? GuestInstance->GetWorld() : nullptr;
        auto* Host = HostWorld ? Cast<AEmpireGrayboxController>(HostWorld->GetFirstPlayerController()) : nullptr;
        auto* Guest = GuestWorld ? Cast<AEmpireGrayboxController>(GuestWorld->GetFirstPlayerController()) : nullptr;
        auto* Mode = HostWorld ? HostWorld->GetAuthGameMode<AEmpireGrayboxGameMode>() : nullptr;
        const auto* HostView = RoomView(HostWorld);
        const auto* GuestView = RoomView(GuestWorld);
        if (!Host || !Guest || !Mode || !HostView || !GuestView)
        {
            return false;
        }
        const auto* Seat = FindSeat(*HostView, GuestId);
        const auto* GuestRound = GuestWorld->GetGameState<AEmpireGameState>()->GetRoundStats();
        const auto* GuestStats = GuestRound ? GuestRound->FindSeat(GuestId) : nullptr;

        switch (Step)
        {
        case EStep::Start:
        {
            auto* Wood = FindWood(GuestWorld);
            OldWood = FindWood(HostWorld);
            const auto* Local = FindSeat(*GuestView, GuestId);
            if (GuestView->Phase != EEmpireMatchPhase::InProgress || !Local || !Local->FarmerId || !Wood ||
                !OldWood.IsValid() || !HasFarmer(GuestWorld, Local->FarmerId))
            {
                return false;
            }
            OldFarmerId = Local->FarmerId;
            OldWoodAmount = OldWood->GetPiece().ResourceLeft;
            OldArena = Mode->GetArena();
            Guest->OnWorldOrderResolved().AddLambda([Reply = GatherReply](EEmpireWorldAction Action, EEmpireCommandResult Result)
            {
                if (Action == EEmpireWorldAction::Gather)
                {
                    *Reply = Result;
                }
            });
            FEmpireWorldOrder Order;
            Order.Action = EEmpireWorldAction::Gather;
            Order.UnitIds.Add(OldFarmerId);
            Order.Target = Wood;
            Guest->ServerIssueWorldOrder(Order);
            return Next(EStep::Gather, TEXT("client's gather acknowledgement"));
        }
        case EStep::Gather:
            if (!GatherReply->IsSet())
            {
                return false;
            }
            if (!Test.TestEqual(TEXT("The actual client gather order was accepted"),
                GatherReply->GetValue(), EEmpireCommandResult::Accepted))
            {
                return Stop();
            }
            // Simulate transport loss (UDP timeout), not a voluntary Leave. The engine logs an Error;
            // treat that as expected so automation still reports the gameplay outcome.
            Test.AddExpectedError(TEXT("BroadcastNetworkFailure"), EAutomationExpectedErrorFlags::Contains, 0);
            Test.AddExpectedError(TEXT("ConnectionTimeout"), EAutomationExpectedErrorFlags::Contains, 0);
            if (UNetDriver* Driver = GuestWorld->GetNetDriver(); Driver && GEngine)
            {
                GEngine->BroadcastNetworkFailure(GuestWorld, Driver, ENetworkFailure::ConnectionTimeout,
                    TEXT("UNetConnection::Tick: Connection TIMED OUT."));
            }
            return Next(EStep::Disconnect, TEXT("the old seat to disconnect and the guest to reach the front menu"));

        case EStep::Disconnect:
            if (!Seat || Seat->bConnected || !GuestView->bFrontMenu)
            {
                return false;
            }
            if (!Test.TestTrue(TEXT("Disconnect reserved the guest's seat and physical farmer"),
                Seat->FarmerId == OldFarmerId && GuestWorld->GetNetMode() == NM_Standalone &&
                HostWorld->GetNetDriver() == OriginalDriver.Get() && !Mode->FindConnectedController(GuestId)))
            {
                return Stop();
            }
            WoodWhenOffline = HostView->Available.Wood;
            HostWorld->GetWorldSettings()->SetTimeDilation(4.0f);
            return Next(EStep::OfflineWork, TEXT("delivery from the accepted gather order while still disconnected"));

        case EStep::OfflineWork:
        {
            if (!Seat || Seat->bConnected || HostView->Available.Wood <= WoodWhenOffline)
            {
                return false;
            }
            const auto* HostRound = HostWorld->GetGameState<AEmpireGameState>()->GetRoundStats();
            const auto* OfflineStats = HostRound ? HostRound->FindSeat(GuestId) : nullptr;
            if (!Test.TestTrue(TEXT("Physical cargo is attributed to the reserved seat even when it is offline"),
                OfflineStats && OfflineStats->Delivered.Wood >= HostView->Available.Wood - WoodWhenOffline))
            {
                return Stop();
            }
            OfflineDelivered = OfflineStats->Delivered.Wood;
            if (!Test.TestTrue(TEXT("Reconnect to last room reclaims the seat after a transport timeout"),
                GuestInstance->GetSubsystem<UEmpireRoomSubsystem>()->Reconnect()))
            {
                return Stop();
            }
            return Next(EStep::Reconnect, TEXT("the new owning connection to reclaim the original seat"));
        }

        case EStep::Reconnect:
        {
            const auto* Local = FindSeat(*GuestView, GuestId);
            auto* OwningServerController = Mode->FindConnectedController(GuestId);
            if (!Seat || !Seat->bConnected || !Local || !Local->bConnected || !OwningServerController ||
                Guest->GetMatchPlayerId() != GuestId || GuestWorld->GetNetMode() != NM_Client ||
                !GuestStats || GuestStats->Delivered.Wood < OfflineDelivered)
            {
                return false;
            }
            if (!Test.TestTrue(TEXT("A new client controller now owns the same farmer, task, and match"),
                Guest != OriginalGuest.Get() && Mode->CanCommandUnit(OwningServerController, OldFarmerId) &&
                !Mode->CanCommandUnit(Host, OldFarmerId) && Mode->GetArena() == OldArena &&
                Local->FarmerId == OldFarmerId && Seat->Troop == EEmpireUnitType::Archer &&
                OldWood.IsValid() && OldWood->GetPiece().ResourceLeft < OldWoodAmount))
            {
                return Stop();
            }
            Test.AddInfo(TEXT("The accepted gather order delivered wood offline; the new connection recovered the same seat."));
            RejoinedGuest = Guest;
            for (const auto& Building : HostView->Buildings) { LastEntityId = FMath::Max(LastEntityId, Building.BuildingId); }
            for (const auto& Unit : HostView->Units) { LastEntityId = FMath::Max(LastEntityId, Unit.UnitId); }
            Guest->ServerPlaceRallyMarker({-2, -1});
            return Next(EStep::Rally, TEXT("the reclaimed seat's new rally command"));
        }
        case EStep::Rally:
            if (!HostWorld->GetGameState<AEmpireGameState>()->FindTeamSignal(EEmpireTeamSignalKind::Rally, GuestId))
            {
                return false;
            }
            Test.TestTrue(TEXT("Authoritative victory reached after reconnect"), Mode->ReportEnemyBaseDestroyed());
            return Next(EStep::Outcome, TEXT("replicated victory"));

        case EStep::Outcome:
            if (GuestView->Phase != EEmpireMatchPhase::Victory || !GuestStats || GuestStats->Delivered.Wood < OfflineDelivered)
            {
                return false;
            }
            Guest->OnCommandResolved.AddDynamic(Probe.Get(), &UEmpireSmokeCommandProbe::Record);
            Guest->ServerReturnToRoom(GuestView->RoundNumber);
            Guest->ServerSubmitCommand(FEmpireCommand{}); // Reliable ordering proves the preceding request was processed.
            return Next(EStep::GuestCannotReset, TEXT("a reply after the guest's unauthorized reset"));

        case EStep::GuestCannotReset:
            if (Probe->Replies.IsEmpty())
            {
                return false;
            }
            if (!Test.TestTrue(TEXT("Only the host can reset the round"), HostView->Phase == EEmpireMatchPhase::Victory))
            {
                return Stop();
            }
            Host->ServerReturnToRoom(HostView->RoundNumber);
            return Next(EStep::Reset, TEXT("a replicated clean lobby on the same connection"));

        case EStep::Reset:
        {
            auto* Wood = FindWood(HostWorld);
            if (GuestView->RoundNumber != 2 || GuestView->Phase != EEmpireMatchPhase::Lobby || !Wood ||
                !GuestWorld->GetGameState<AEmpireGameState>()->GetTeamSignals().IsEmpty() || !GuestRound)
            {
                return false;
            }
            if (!Test.TestTrue(TEXT("Reset keeps the connections and identities, rebuilds the board, and clears round state"),
                Guest == RejoinedGuest.Get() && HostWorld->GetNetDriver() == OriginalDriver.Get() &&
                Host->GetMatchPlayerId() == HostId && Guest->GetMatchPlayerId() == GuestId &&
                !OldWood.IsValid() && Wood->GetPiece().ResourceLeft == OldWoodAmount && Mode->GetArena() != OldArena &&
                GuestView->Units.IsEmpty() && GuestView->Buildings.IsEmpty() && GuestView->ElapsedSeconds == 0 &&
                GuestRound->Seats.IsEmpty() && GuestView->Players.Num() == 2 &&
                !GuestView->Players.ContainsByPredicate([](const auto& P)
                    { return P.bReady || P.Seat != EEmpireFacility::None || !P.bConnected; })))
            {
                return Stop();
            }
            ChooseAndReady(*Guest, EEmpireFacility::Workshop, EEmpireUnitType::Ram);
            ChooseAndReady(*Host, EEmpireFacility::Castle, EEmpireUnitType::Guard);
            return Next(EStep::RoundTwo, TEXT("a second replicated match with new IDs and roles"));
        }
        case EStep::RoundTwo:
            if (GuestView->Phase != EEmpireMatchPhase::InProgress || GuestView->Units.Num() != 2 ||
                GuestView->Buildings.Num() != 1 || !GuestStats)
            {
                return false;
            }
            Test.TestTrue(TEXT("Second round has fresh rule IDs and a newly selected role on the reclaimed identity"),
                !GuestView->Units.ContainsByPredicate([this](const auto& Unit) { return Unit.UnitId <= LastEntityId; }) &&
                GuestView->Buildings[0].BuildingId > LastEntityId && Seat && Seat->Troop == EEmpireUnitType::Ram);
            Test.TestTrue(TEXT("Second round stats begin empty, with no first unit or offline deliveries carried over"),
                GuestStats->MilitaryProduced == 0 && GuestStats->FirstMilitarySecond == INDEX_NONE &&
                GuestStats->Delivered.Food == 0 && GuestStats->Delivered.Wood == 0 && GuestStats->Delivered.Gold == 0);
            Test.TestTrue(TEXT("Second round can also reach defeat"),
                Mode->ReportFriendlyBuildingDestroyed(GuestView->Buildings[0].BuildingId));
            return Next(EStep::Defeat, TEXT("replicated defeat"));

        case EStep::Defeat:
            if (GuestView->Phase != EEmpireMatchPhase::Defeat)
            {
                return false;
            }
            // Unreal reports a normal listen-driver shutdown as a network error, even with our room notice.
            Test.AddExpectedError(TEXT("UEngine::BroadcastNetworkFailure: FailureType = (FailureReceived|ConnectionLost),"),
                EAutomationExpectedErrorFlags::Contains, -1);
            Test.AddExpectedErrorPlain(TEXT("Network Failure: GameNetDriver[FailureReceived]"),
                EAutomationExpectedErrorFlags::Contains, -1);
            HostInstance->GetSubsystem<UEmpireRoomSubsystem>()->LeaveToFront();
            return Next(EStep::HostClosed, TEXT("a graceful return to the menu after the host closes the room"));

        case EStep::HostClosed:
            if (!HostView->bFrontMenu || !GuestView->bFrontMenu)
            {
                return false;
            }
            Test.TestTrue(TEXT("Closing the room releases the network session on both peers"),
                HostWorld->GetNetMode() == NM_Standalone && GuestWorld->GetNetMode() == NM_Standalone);
            Test.AddInfo(TEXT("Victory, in-place reset, fresh second-round IDs, defeat, and host close all replicated."));
            return Stop();

        default: return false;
        }
    }

private:
    enum class EStep { Join, Start, Gather, Disconnect, OfflineWork, Reconnect, Rally, Outcome, GuestCannotReset,
        Reset, RoundTwo, Defeat, HostClosed, Teardown };

    bool FindPeers()
    {
        AEmpireGrayboxController* Host = nullptr;
        AEmpireGrayboxController* Guest = nullptr;
        for (const FWorldContext& Context : GEditor->GetWorldContexts())
        {
            auto* World = Context.World();
            if (Context.WorldType != EWorldType::PIE || !World)
            {
                continue;
            }
            auto* Player = Cast<AEmpireGrayboxController>(World->GetFirstPlayerController());
            if (Player && Player->IsLocalController() && Player->GetMatchPlayerId() != 0)
            {
                if (World->GetNetMode() == NM_ListenServer) { Host = Player; }
                if (World->GetNetMode() == NM_Client) { Guest = Player; }
            }
        }
        if (!Host || !Guest)
        {
            return false;
        }
        const auto* HostView = RoomView(Host->GetWorld());
        auto* ServerConnection = Guest->GetWorld()->GetNetDriver()->ServerConnection.Get();
        if (!Test.TestTrue(TEXT("Two-seat PIE uses a real remote owning connection"),
            HostView && HostView->RequiredPlayers == 2 && !Guest->HasAuthority() && ServerConnection))
        {
            return Stop();
        }
        HostInstance = Host->GetGameInstance();
        GuestInstance = Guest->GetGameInstance();
        OriginalDriver = Host->GetWorld()->GetNetDriver();
        OriginalGuest = Guest;
        HostId = Host->GetMatchPlayerId();
        GuestId = Guest->GetMatchPlayerId();
        HostPort = ServerConnection->GetAddrPort();
        ChooseAndReady(*Guest, EEmpireFacility::ArcheryRange, EEmpireUnitType::Archer);
        ChooseAndReady(*Host, EEmpireFacility::Barracks, EEmpireUnitType::Swordsman);
        return Next(EStep::Start, TEXT("the two-seat match to start"));
    }

    bool Next(EStep NewStep, const TCHAR* Description)
    {
        Step = NewStep;
        Stage = Description;
        Deadline = FPlatformTime::Seconds() + 30.0;
        return false;
    }

    bool Stop()
    {
        if (GEditor->IsPlaySessionRequestQueued()) { GEditor->CancelRequestPlaySession(); }
        if (GEditor->IsPlayingSessionInEditor()) { GEditor->RequestEndPlayMap(); }
        return Next(EStep::Teardown, TEXT("PIE teardown"));
    }

    FAutomationTestBase& Test;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TStrongObjectPtr<UEmpireSmokeCommandProbe> Probe;
    TWeakObjectPtr<UGameInstance> HostInstance, GuestInstance;
    TWeakObjectPtr<UNetDriver> OriginalDriver;
    TWeakObjectPtr<AEmpireGrayboxController> OriginalGuest, RejoinedGuest;
    TWeakObjectPtr<AEmpireGrayboxPiece> OldWood;
    const AEmpireGrayboxArena* OldArena = nullptr;
    TSharedRef<TOptional<EEmpireCommandResult>> GatherReply = MakeShared<TOptional<EEmpireCommandResult>>();
    EStep Step = EStep::Join;
    const TCHAR* Stage = TEXT("two local loopback worlds");
    double Deadline = FPlatformTime::Seconds() + 60.0;
    int32 HostId = 0, GuestId = 0, HostPort = 0, OldFarmerId = 0, OldWoodAmount = 0, WoodWhenOffline = 0, LastEntityId = 0;
    int32 OfflineDelivered = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEmpireRoomLoopback, "EmpireDota.Editor.RoomLoopback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEmpireRoomLoopback::RunTest(const FString&)
{
    if (!GEditor || GEditor->IsPlaySessionInProgress())
    {
        AddError(TEXT("Run this test in an editor with no active Play In Editor session."));
        return false;
    }
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings(NewObject<ULevelEditorPlaySettings>());
    Settings->SetPlayNetMode(EPlayNetMode::PIE_ListenServer);
    Settings->SetRunUnderOneProcess(true);
    Settings->SetPlayNumberOfClients(2);
    Settings->bLaunchSeparateServer = false;
    Settings->NetworkEmulationSettings.bIsNetworkEmulationEnabled = false;

    FRequestPlaySessionParams Request;
    Request.EditorPlaySettings = Settings.Get();
    Request.GameModeOverride = AEmpireTwoSeatTestMode::StaticClass();
    Request.GlobalMapOverride = TEXT("/Engine/Maps/Entry");
    Request.bAllowOnlineSubsystem = false;
    GEditor->RequestPlaySession(Request);
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FExerciseRoomLoopback>(*this, MoveTemp(Settings)));
    return true;
}

#endif
