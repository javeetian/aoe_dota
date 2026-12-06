#include "EmpireSmokeTypes.h"

#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, EmpireDotaEditorTests);

#if WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "EmpireGameState.h"
#include "EmpirePlayerController.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
UWorld* FindPIEWorld(ENetMode Mode)
{
    for (const FWorldContext& Context : GEditor->GetWorldContexts())
    {
        UWorld* World = Context.World();
        if (Context.WorldType == EWorldType::PIE && World && World->GetNetMode() == Mode)
        {
            return World;
        }
    }
    return nullptr;
}

void Choose(AEmpirePlayerController& Player, EEmpireFacility Seat, EEmpireUnitType Troop)
{
    FEmpireCommand Command;
    Command.Kind = EEmpireCommandKind::ChooseLoadout;
    Command.Seat = Seat;
    Command.Troop = Troop;
    Player.ServerSubmitCommand(Command);
}

void Ready(AEmpirePlayerController& Player)
{
    FEmpireCommand Command;
    Command.Kind = EEmpireCommandKind::SetReady;
    Command.bReady = true;
    Player.ServerSubmitCommand(Command);
}

class FExerciseEmpirePIE final : public IAutomationLatentCommand
{
public:
    FExerciseEmpirePIE(FAutomationTestBase& InTest, TStrongObjectPtr<ULevelEditorPlaySettings> InSettings)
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
            Test.AddError(FString::Printf(TEXT("PIE did not reach %s before the timeout."), StepName()));
            return Step == EStep::Teardown ? true : StopPIE();
        }
        if (Step == EStep::Teardown)
        {
            return false;
        }

        UWorld* HostWorld = FindPIEWorld(NM_ListenServer);
        UWorld* ClientWorld = FindPIEWorld(NM_Client);
        if (!HostWorld || !ClientWorld)
        {
            return false;
        }

        auto* Host = Cast<AEmpirePlayerController>(HostWorld->GetFirstPlayerController());
        auto* Client = Cast<AEmpirePlayerController>(ClientWorld->GetFirstPlayerController());
        auto* Mode = HostWorld->GetAuthGameMode<AEmpireSmokeGameMode>();
        const auto* HostState = HostWorld->GetGameState<AEmpireGameState>();
        const auto* ClientState = ClientWorld->GetGameState<AEmpireGameState>();
        if (!Host || !Host->IsLocalController() || !Client || !Mode || !HostState || !ClientState)
        {
            return false;
        }
        const auto& HostView = HostState->Snapshot;
        const auto& ClientView = ClientState->Snapshot;
        const int32 HostId = Host->GetMatchPlayerId();
        const int32 ClientId = Client->GetMatchPlayerId();

        switch (Step)
        {
        case EStep::Join:
            if (HostId == 0 || ClientId == 0 || ClientView.Players.Num() != 2)
            {
                return false;
            }
            if (!Test.TestTrue(TEXT("The test is using a remote owning controller"), !Client->HasAuthority() &&
                HostId != ClientId && HostView.RequiredPlayers == 2 && ClientView.RequiredPlayers == 2))
            {
                return StopPIE();
            }

            Client->OnCommandResolved.AddDynamic(Probe.Get(), &UEmpireSmokeCommandProbe::Record);
            Choose(*Host, EEmpireFacility::Barracks, EEmpireUnitType::Swordsman);
            Choose(*Client, EEmpireFacility::Barracks, EEmpireUnitType::Spearman);
            return Next(EStep::DuplicateSeat);

        case EStep::DuplicateSeat:
            if (Probe->Replies.IsEmpty())
            {
                return false;
            }
            if (!ExpectReply(0, EEmpireCommandKind::ChooseLoadout, EEmpireCommandResult::SeatTaken))
            {
                return StopPIE();
            }
            Choose(*Client, EEmpireFacility::ArcheryRange, EEmpireUnitType::Archer);
            Ready(*Client);
            Ready(*Host);
            return Next(EStep::Start);

        case EStep::Start:
            if (ClientView.Phase != EEmpireMatchPhase::InProgress || Probe->Replies.Num() < 3)
            {
                return false;
            }
            if (!ExpectReply(1, EEmpireCommandKind::ChooseLoadout, EEmpireCommandResult::Accepted) ||
                !ExpectReply(2, EEmpireCommandKind::SetReady, EEmpireCommandResult::Accepted))
            {
                return StopPIE();
            }
            return StartWorldWork(*HostWorld, *Mode, *Host, HostView, ClientView, HostId, ClientId);

        case EStep::Construction:
        {
            const auto* Building = ClientView.Buildings.FindByPredicate([this](const FEmpireBuildingView& View)
            {
                return View.BuildingId == RangeId;
            });
            if (!Building || Building->ConstructionSeconds != 0)
            {
                return false;
            }

            FEmpireCommand Command;
            Command.Kind = EEmpireCommandKind::Train;
            Command.BuildingId = RangeId;
            Command.Troop = EEmpireUnitType::Knight;
            Client->ServerSubmitCommand(Command);
            Command.Troop = EEmpireUnitType::Archer;
            Client->ServerSubmitCommand(Command);
            Command.Kind = EEmpireCommandKind::Research;
            Command.BuildingId = MainBaseId;
            Command.Upgrade = EEmpireTechnology::CarryCapacity;
            Client->ServerSubmitCommand(Command);
            return Next(EStep::Production);
        }
        case EStep::Production:
            if (Probe->Replies.Num() < 6)
            {
                return false;
            }
            if (!ExpectReply(3, EEmpireCommandKind::Train, EEmpireCommandResult::InvalidLoadout) ||
                !ExpectReply(4, EEmpireCommandKind::Train, EEmpireCommandResult::Accepted) ||
                !ExpectReply(5, EEmpireCommandKind::Research, EEmpireCommandResult::Accepted))
            {
                return StopPIE();
            }
            if (ClientView.FarmerCarryCapacity <= InitialCarryCapacity)
            {
                return false;
            }
            Test.TestTrue(TEXT("The client's trained archer is replicated with that client's owner ID"),
                ClientView.Units.ContainsByPredicate([ClientId](const FEmpireUnitView& View)
                {
                    return View.OwnerId == ClientId && View.Type == EEmpireUnitType::Archer;
                }));
            Test.TestEqual(TEXT("Both worlds see the same team technology effect"),
                ClientView.FarmerCarryCapacity, HostView.FarmerCarryCapacity);
            Test.TestTrue(TEXT("The authoritative win event is accepted"), Mode->ReportEnemyBaseDestroyed());
            return Next(EStep::Victory);

        case EStep::Victory:
            return ClientView.Phase == EEmpireMatchPhase::Victory ? StopPIE() : false;

        case EStep::Teardown:
            return false;
        }
        return false;
    }

private:
    enum class EStep { Join, DuplicateSeat, Start, Construction, Production, Victory, Teardown };

    const TCHAR* StepName() const
    {
        switch (Step)
        {
        case EStep::Join: return TEXT("two connected players");
        case EStep::DuplicateSeat: return TEXT("duplicate seat reply");
        case EStep::Start: return TEXT("replicated match start");
        case EStep::Construction: return TEXT("replicated archery range");
        case EStep::Production: return TEXT("training and research completion");
        case EStep::Victory: return TEXT("replicated victory");
        case EStep::Teardown: return TEXT("PIE teardown");
        }
        return TEXT("unknown stage");
    }

    bool Next(EStep NewStep)
    {
        Step = NewStep;
        Deadline = FPlatformTime::Seconds() + 40.0;
        return false;
    }

    bool StopPIE()
    {
        if (GEditor->IsPlaySessionRequestQueued())
        {
            GEditor->CancelRequestPlaySession();
        }
        if (GEditor->IsPlayingSessionInEditor())
        {
            GEditor->RequestEndPlayMap();
        }
        return Next(EStep::Teardown);
    }

    bool ExpectReply(int32 Index, EEmpireCommandKind Kind, EEmpireCommandResult Result)
    {
        const auto& Reply = Probe->Replies[Index];
        return Test.TestTrue(FString::Printf(TEXT("Expected reply at index %d (received kind %d, result %d)"),
            Index, static_cast<int32>(Reply.Kind), static_cast<int32>(Reply.Result)),
            Reply.Kind == Kind && Reply.Result == Result);
    }

    bool StartWorldWork(UWorld& World, AEmpireSmokeGameMode& Mode, AEmpirePlayerController& Host,
        const FEmpireMatchSnapshot& HostView, const FEmpireMatchSnapshot& ClientView, int32 HostId, int32 ClientId)
    {
        const auto FindFarmer = [&HostView](int32 Id)
        {
            const auto* Player = HostView.Players.FindByPredicate([Id](const FEmpirePlayerView& View)
            {
                return View.PlayerId == Id;
            });
            return Player ? Player->FarmerId : 0;
        };
        const auto* MainBase = HostView.Buildings.FindByPredicate([](const FEmpireBuildingView& View)
        {
            return View.Type == EEmpireFacility::MainBase;
        });
        const int32 HostFarmer = FindFarmer(HostId);
        const int32 ClientFarmer = FindFarmer(ClientId);
        if (!Test.TestTrue(TEXT("Both players have one farmer and share a main base"),
            HostFarmer != 0 && ClientFarmer != 0 && HostFarmer != ClientFarmer && MainBase &&
            ClientView.Units.Num() == 2))
        {
            return StopPIE();
        }
        Test.TestTrue(TEXT("The host cannot command the client's farmer"),
            Mode.CanCommandUnit(&Host, HostFarmer) && !Mode.CanCommandUnit(&Host, ClientFarmer));

        // Save snapshot values before an authoritative event publishes a replacement.
        MainBaseId = MainBase->BuildingId;
        InitialCarryCapacity = HostView.FarmerCarryCapacity;
        World.GetWorldSettings()->SetTimeDilation(8.0f);

        FEmpireResources Cargo;
        Cargo.Food = 60;
        Cargo.Gold = 25;
        Test.TestTrue(TEXT("The authoritative delivery is accepted"), Mode.ReportResourceDelivered(Cargo));
        auto Result = EEmpireCommandResult::InvalidCommand;
        RangeId = Mode.BeginValidatedConstruction(&Host, HostFarmer, EEmpireFacility::ArcheryRange, Result);
        if (!Test.TestTrue(TEXT("The host's farmer can construct another seat's facility"),
            RangeId != 0 && Result == EEmpireCommandResult::Accepted))
        {
            return StopPIE();
        }
        return Next(EStep::Construction);
    }

    FAutomationTestBase& Test;
    // Keep the temporary settings alive until PIE has shut down.
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TStrongObjectPtr<UEmpireSmokeCommandProbe> Probe;
    EStep Step = EStep::Join;
    double Deadline = FPlatformTime::Seconds() + 60.0;
    int32 MainBaseId = 0;
    int32 RangeId = 0;
    int32 InitialCarryCapacity = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEmpireTwoPlayerSmoke, "EmpireDota.Editor.TwoPlayerSmoke",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEmpireTwoPlayerSmoke::RunTest(const FString&)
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
    Request.GameModeOverride = AEmpireSmokeGameMode::StaticClass();
    Request.GlobalMapOverride = TEXT("/Engine/Maps/Entry");
    Request.bAllowOnlineSubsystem = false;
    GEditor->RequestPlaySession(Request);
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FExerciseEmpirePIE>(*this, MoveTemp(Settings)));
    return true;
}

#endif
