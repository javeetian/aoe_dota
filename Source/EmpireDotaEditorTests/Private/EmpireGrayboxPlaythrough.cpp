#if WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "EmpireGameState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/EmpireGrayboxGameMode.h"
#include "Graybox/EmpireGrayboxPiece.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
UWorld* GrayboxPIEWorld(ENetMode Mode)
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

AEmpireGrayboxPiece* PieceOf(UWorld& World, EEmpirePieceKind Kind, int32 RuleId = 0)
{
    for (TActorIterator<AEmpireGrayboxPiece> It(&World); It; ++It)
    {
        const auto& State = It->GetPiece();
        if (State.Kind == Kind && (RuleId == 0 || State.RuleId == RuleId))
        {
            return *It;
        }
    }
    return nullptr;
}

AEmpireGrayboxPiece* WoodNode(UWorld& World)
{
    for (TActorIterator<AEmpireGrayboxPiece> It(&World); It; ++It)
    {
        if (It->GetPiece().Kind == EEmpirePieceKind::Resource && It->GetPiece().Resource == EEmpireResourceKind::Wood)
        {
            return *It;
        }
    }
    return nullptr;
}

void ChooseAndReady(AEmpireGrayboxController& Player, EEmpireFacility Seat, EEmpireUnitType Troop)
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

void Issue(AEmpireGrayboxController& Player, EEmpireWorldAction Action, int32 Unit,
    AEmpireGrayboxPiece* Target, EEmpireFacility Facility = EEmpireFacility::None)
{
    FEmpireWorldOrder Order;
    Order.Action = Action;
    Order.UnitIds.Add(Unit);
    Order.Target = Target;
    Order.Facility = Facility;
    Player.ServerIssueWorldOrder(Order);
}

class FPlayEmpireGraybox final : public IAutomationLatentCommand
{
public:
    FPlayEmpireGraybox(FAutomationTestBase& InTest, TStrongObjectPtr<ULevelEditorPlaySettings> InSettings, bool bInNetworked)
        : Test(InTest), Settings(MoveTemp(InSettings)), bNetworked(bInNetworked)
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
            Test.AddError(FString::Printf(TEXT("Graybox did not reach '%s' before timeout."), StepName));
            return Step == EStep::Teardown ? true : Stop();
        }
        if (Step == EStep::Teardown)
        {
            return false;
        }

        auto* Authority = GrayboxPIEWorld(bNetworked ? NM_ListenServer : NM_Standalone);
        auto* Orders = bNetworked ? GrayboxPIEWorld(NM_Client) : Authority;
        if (!Authority || !Orders || !Authority->GetAuthGameMode<AEmpireGrayboxGameMode>())
        {
            return false;
        }
        auto* Host = Cast<AEmpireGrayboxController>(Authority->GetFirstPlayerController());
        auto* Issuer = Cast<AEmpireGrayboxController>(Orders->GetFirstPlayerController());
        const auto* Server = Authority->GetGameState<AEmpireGameState>();
        const auto* Viewer = Orders->GetGameState<AEmpireGameState>();
        if (!Host || !Issuer || !Server || !Viewer || !Issuer->IsLocalController())
        {
            return false;
        }
        const int32 PlayerId = Issuer->GetMatchPlayerId();
        const auto& ServerView = Server->Snapshot;
        const auto& ClientView = Viewer->Snapshot;
        const int32 ExpectedPlayers = bNetworked ? 5 : 1;

        switch (Step)
        {
        case EStep::Join:
        {
            if (PlayerId == 0 || Host->GetMatchPlayerId() == 0 || ClientView.Players.Num() != ExpectedPlayers)
            {
                return false;
            }
            if (!Test.TestTrue(TEXT("The graybox uses the intended default map, room size and owning controller"),
                ServerView.RequiredPlayers == ExpectedPlayers && ClientView.RequiredPlayers == ExpectedPlayers &&
                Issuer->HasAuthority() != bNetworked && (!bNetworked || Host->GetMatchPlayerId() != PlayerId)))
            {
                return Stop();
            }
            if (bNetworked)
            {
                TArray<AEmpireGrayboxController*> ExtraClients;
                for (const FWorldContext& Context : GEditor->GetWorldContexts())
                {
                    UWorld* World = Context.World();
                    if (Context.WorldType == EWorldType::PIE && World && World != Orders && World->GetNetMode() == NM_Client)
                    {
                        auto* Extra = Cast<AEmpireGrayboxController>(World->GetFirstPlayerController());
                        if (!Extra || Extra->GetMatchPlayerId() == 0)
                        {
                            return false;
                        }
                        ExtraClients.Add(Extra);
                    }
                }
                if (ExtraClients.Num() != 3)
                {
                    return false;
                }
                ChooseAndReady(*ExtraClients[0], EEmpireFacility::Stable, EEmpireUnitType::Knight);
                ChooseAndReady(*ExtraClients[1], EEmpireFacility::Workshop, EEmpireUnitType::Ram);
                ChooseAndReady(*ExtraClients[2], EEmpireFacility::Castle, EEmpireUnitType::Guard);
                ChooseAndReady(*Host, EEmpireFacility::ArcheryRange, EEmpireUnitType::Archer);
                Issuer->ServerPlaceRallyMarker({0, -1});
            }
            ChooseAndReady(*Issuer, EEmpireFacility::Barracks, EEmpireUnitType::Swordsman);
            return Next(EStep::Farmers, TEXT("physical farmers"));
        }
        case EStep::Farmers:
        {
            if (ClientView.Phase != EEmpireMatchPhase::InProgress ||
                ClientView.Units.Num() != ExpectedPlayers)
            {
                return false;
            }
            for (const auto& Seat : ClientView.Players)
            {
                const auto* Body = Seat.FarmerId > 0 ? PieceOf(*Orders, EEmpirePieceKind::FriendlyUnit, Seat.FarmerId) : nullptr;
                if (!Body)
                {
                    return false;
                }
                if (!Test.TestTrue(TEXT("Each seat's farmer is visible with its distinct player ID"),
                    Body->GetPiece().PlayerId == Seat.PlayerId && Body->GetPiece().Unit == EEmpireUnitType::Farmer))
                {
                    return Stop();
                }
            }
            const auto* Unit = ClientView.Units.FindByPredicate([PlayerId](const FEmpireUnitView& U)
                { return U.OwnerId == PlayerId && U.Type == EEmpireUnitType::Farmer; });
            auto* Farmer = Unit ? PieceOf(*Orders, EEmpirePieceKind::FriendlyUnit, Unit->UnitId) : nullptr;
            auto* Resource = WoodNode(*Authority);
            if (!Farmer || !Resource || !WoodNode(*Orders))
            {
                return false;
            }
            Authority->GetWorldSettings()->SetTimeDilation(8.0f);
            FarmerId = Unit->UnitId;
            InitialPosition = Farmer->GetActorLocation();
            InitialWood = ServerView.Available.Wood;
            InitialNodeAmount = Resource->GetPiece().ResourceLeft;
            if (bNetworked)
            {
                const auto* HostUnit = ClientView.Units.FindByPredicate([PlayerId](const FEmpireUnitView& U)
                    { return U.OwnerId != PlayerId && U.Type == EEmpireUnitType::Farmer; });
                if (!HostUnit || !PieceOf(*Orders, EEmpirePieceKind::FriendlyUnit, HostUnit->UnitId))
                {
                    return false;
                }
                Issuer->OnWorldOrderResolved().AddLambda([Result = RejectedOrder](EEmpireWorldAction Action, EEmpireCommandResult Reply)
                {
                    if (Action == EEmpireWorldAction::Move)
                    {
                        *Result = Reply;
                    }
                });
                FEmpireWorldOrder WrongOwner;
                WrongOwner.Action = EEmpireWorldAction::Move;
                WrongOwner.UnitIds.Add(HostUnit->UnitId);
                WrongOwner.Destination = {-12, 1};
                Issuer->ServerIssueWorldOrder(WrongOwner);
                return Next(EStep::Ownership, TEXT("rejection of a remote command to another player's farmer"));
            }
            return BeginGather(*Issuer, *Orders);
        }
        case EStep::Ownership:
            if (!RejectedOrder->IsSet())
            {
                return false;
            }
            if (!Test.TestEqual(TEXT("Another player's farmer rejects a real client RPC"),
                RejectedOrder->GetValue(), EEmpireCommandResult::NotOwned))
            {
                return Stop();
            }
            if (!Test.TestTrue(TEXT("A marker requested from the lobby was not published"), Server->GetTeamSignals().IsEmpty()))
            {
                return Stop();
            }
            Issuer->ServerPlaceRallyMarker({10000, 10000});
            Issuer->ServerPlaceRallyMarker(FIntPoint::ZeroValue);
            Issuer->ServerPlaceRallyMarker({1, 0});
            return Next(EStep::Rally, TEXT("a valid rally replicated to all clients"));
        case EStep::Rally:
        {
            const auto* Marker = Server->FindTeamSignal(EEmpireTeamSignalKind::Rally, PlayerId);
            if (!Marker)
            {
                return false;
            }
            if (!Test.TestTrue(TEXT("The valid rally survives an invalid cell and an immediate second request"),
                Server->GetTeamSignals().Num() == 1 && Marker->Location.IsNearlyZero() &&
                Marker->ExpiresAtSecond - Marker->PublishedSecond == 12))
            {
                return Stop();
            }
            return AllClientsSeeSignal(*Marker) ? BeginGather(*Issuer, *Orders) : false;
        }

        case EStep::Pickup:
        {
            const auto* Farmer = PieceOf(*Authority, EEmpirePieceKind::FriendlyUnit, FarmerId);
            const auto* Node = WoodNode(*Authority);
            if (!Farmer || !Node || Farmer->GetPiece().CarriedAmount == 0)
            {
                return false;
            }
            Carried = Farmer->GetPiece().CarriedAmount;
            if (!Test.TestTrue(TEXT("The farmer walks to wood, and picking it up does not credit the treasury"),
                ServerView.Available.Wood == InitialWood && Node->GetPiece().ResourceLeft == InitialNodeAmount - Carried &&
                Farmer->GetPiece().CarriedResource == EEmpireResourceKind::Wood &&
                FVector::Dist2D(Farmer->GetActorLocation(), InitialPosition) > 180.0))
            {
                return Stop();
            }
            return Next(EStep::Delivery, TEXT("a physical delivery visible to the player"));
        }
        case EStep::Delivery:
        {
            if (ServerView.Available.Wood > InitialWood && !bSawDelivery)
            {
                const auto* Farmer = PieceOf(*Authority, EEmpirePieceKind::FriendlyUnit, FarmerId);
                const auto* Base = PieceOf(*Authority, EEmpirePieceKind::FriendlyBase);
                if (!Test.TestTrue(TEXT("Wood is deposited at the main base and the farmer's cargo becomes empty"),
                    Farmer && Base && Farmer->GetPiece().CarriedAmount == 0 &&
                    FVector::Dist2D(Farmer->GetActorLocation(), Base->GetActorLocation()) < 225.0 &&
                    ServerView.Available.Wood == InitialWood + Carried))
                {
                    return Stop();
                }
                bSawDelivery = true;
            }
            if (!bSawDelivery || ClientView.Available.Wood < InitialWood + Carried)
            {
                return false;
            }
            AEmpireGrayboxPiece* Plot = nullptr;
            for (TActorIterator<AEmpireGrayboxPiece> It(Orders); It; ++It)
            {
                if (It->GetPiece().Kind == EEmpirePieceKind::Plot &&
                    (!Plot || It->GetActorLocation().Y > Plot->GetActorLocation().Y))
                {
                    Plot = *It;
                }
            }
            if (!Plot)
            {
                return StopWithError(TEXT("No vacant plot was replicated."));
            }
            if (!Test.TestEqual(TEXT("No military building exists before the plot order"), ServerView.Buildings.Num(), 1))
            {
                return Stop();
            }
            PlotPosition = Plot->GetActorLocation();
            Issue(*Issuer, EEmpireWorldAction::Construct, FarmerId, Plot, EEmpireFacility::Barracks);
            return Next(EStep::Construction, TEXT("construction at the chosen plot"));
        }
        case EStep::Construction:
        {
            const auto* Site = PieceOf(*Authority, EEmpirePieceKind::Facility);
            const auto* Farmer = PieceOf(*Authority, EEmpirePieceKind::FriendlyUnit, FarmerId);
            if (!Site || !Farmer)
            {
                return false;
            }
            BuildingId = Site->GetPiece().RuleId;
            const auto* Building = ServerView.Buildings.FindByPredicate([Id = BuildingId](const FEmpireBuildingView& B)
                { return B.BuildingId == Id; });
            if (!Test.TestTrue(TEXT("Arrival starts construction at the same plot and uses the starter reserve"),
                Site->GetActorLocation().Equals(PlotPosition) && Site->GetPiece().bConstructing &&
                FVector::Dist2D(Farmer->GetActorLocation(), PlotPosition) < 225.0 &&
                Building && Building->BuilderId == FarmerId && Building->ConstructionSeconds > 0 &&
                ServerView.Available.Wood >= InitialWood + Carried))
            {
                return Stop();
            }
            return Next(EStep::Train, TEXT("construction completion on the player's screen"));
        }
        case EStep::Train:
        {
            const auto* Site = PieceOf(*Orders, EEmpirePieceKind::Facility, BuildingId);
            const auto* Building = ClientView.Buildings.FindByPredicate([Id = BuildingId](const FEmpireBuildingView& B)
                { return B.BuildingId == Id; });
            if (!Site || Site->GetPiece().bConstructing || !Building || Building->ConstructionSeconds != 0)
            {
                return false;
            }
            if (const auto* Marker = Viewer->FindTeamSignal(EEmpireTeamSignalKind::Rally, PlayerId);
                Marker && !Test.TestFalse(TEXT("The client no longer considers the old rally active"),
                    Marker->IsActive(ClientView.ElapsedSeconds)))
            {
                return Stop();
            }
            FEmpireCommand Command;
            Command.Kind = EEmpireCommandKind::Train;
            Command.BuildingId = BuildingId;
            Command.Troop = EEmpireUnitType::Swordsman;
            Issuer->ServerSubmitCommand(Command);
            return Next(EStep::Army, TEXT("a trained swordsman at the producing barracks"));
        }
        case EStep::Army:
        {
            const auto* Unit = ClientView.Units.FindByPredicate([PlayerId](const FEmpireUnitView& U)
                { return U.OwnerId == PlayerId && U.Type == EEmpireUnitType::Swordsman; });
            const auto* Soldier = Unit ? PieceOf(*Orders, EEmpirePieceKind::FriendlyUnit, Unit->UnitId) : nullptr;
            auto* Tower = PieceOf(*Orders, EEmpirePieceKind::Outpost);
            if (!Soldier || !Tower)
            {
                return false;
            }
            if (!Test.TestTrue(TEXT("A real military actor spawns beside its producing barracks for the issuing player"),
                Unit->SpawnBuildingId == BuildingId && Soldier->GetPiece().PlayerId == PlayerId &&
                FVector::Dist2D(Soldier->GetActorLocation(), PlotPosition) < 225.0))
            {
                return Stop();
            }
            SoldierId = Unit->UnitId;
            Issue(*Issuer, EEmpireWorldAction::Attack, SoldierId, Tower);
            return Next(EStep::Outpost, TEXT("the swordsman destroys the enemy outpost"));
        }
        case EStep::Outpost:
        {
            if (PieceOf(*Orders, EEmpirePieceKind::Outpost) || PieceOf(*Authority, EEmpirePieceKind::Outpost))
            {
                return false;
            }
            auto* Base = PieceOf(*Orders, EEmpirePieceKind::EnemyBase);
            const auto* Soldier = PieceOf(*Authority, EEmpirePieceKind::FriendlyUnit, SoldierId);
            if (!Test.TestTrue(TEXT("The defended outpost deals damage but destroying it does not end the game"),
                Soldier && Soldier->GetPiece().Health < Soldier->GetPiece().MaxHealth &&
                ServerView.Phase == EEmpireMatchPhase::InProgress && Base && Base->GetPiece().Health > 0))
            {
                return Stop();
            }
            if (bNetworked)
            {
                return Next(EStep::BaseAlert, TEXT("an AI raid damaging the main base and notifying all clients"));
            }
            Issue(*Issuer, EEmpireWorldAction::Attack, SoldierId, Base);
            return Next(EStep::Victory, TEXT("health-based victory on the player and server"));
        }
        case EStep::BaseAlert:
        {
            const auto* HomeBase = PieceOf(*Authority, EEmpirePieceKind::FriendlyBase);
            if (!HomeBase)
            {
                return false;
            }
            const auto* Alert = Server->FindTeamSignal(EEmpireTeamSignalKind::MainBaseUnderAttack, 0);
            if (HomeBase->GetPiece().Health == HomeBase->GetPiece().MaxHealth)
            {
                return Alert ? StopWithError(TEXT("The alert appeared before the main base took damage.")) : false;
            }
            if (!Test.TestTrue(TEXT("Actual main base damage produces a server-owned, time-limited alert"),
                Alert && Alert->Location.Equals(HomeBase->GetActorLocation()) &&
                Alert->ExpiresAtSecond - Alert->PublishedSecond == 8))
            {
                return Stop();
            }
            auto* Base = PieceOf(*Orders, EEmpirePieceKind::EnemyBase);
            if (!Base || !AllClientsSeeSignal(*Alert))
            {
                return false;
            }
            Issue(*Issuer, EEmpireWorldAction::Attack, SoldierId, Base);
            return Next(EStep::Victory, TEXT("health-based victory on the player and server"));
        }
        case EStep::Victory:
        {
            const auto* Base = PieceOf(*Authority, EEmpirePieceKind::EnemyBase);
            const auto* ReplicatedBase = PieceOf(*Orders, EEmpirePieceKind::EnemyBase);
            if (Base && Base->GetPiece().Health > 0 && Base->GetPiece().Health < Base->GetPiece().MaxHealth &&
                ServerView.Phase == EEmpireMatchPhase::InProgress)
            {
                bSawCombat = true;
            }
            if (ClientView.Phase != EEmpireMatchPhase::Victory || !ReplicatedBase || ReplicatedBase->GetPiece().Health > 0)
            {
                return false;
            }
            for (const FWorldContext& Context : GEditor->GetWorldContexts())
            {
                UWorld* World = Context.World();
                if (Context.WorldType == EWorldType::PIE && World && World->GetNetMode() == NM_Client)
                {
                    const auto* Peer = World->GetGameState<AEmpireGameState>();
                    if (!Peer || Peer->Snapshot.Phase != EEmpireMatchPhase::Victory)
                    {
                        return false;
                    }
                }
            }
            Test.TestTrue(TEXT("Damage precedes victory, which requires zero enemy main base HP"),
                bSawCombat && Base && Base->GetPiece().Health == 0 && ServerView.Phase == EEmpireMatchPhase::Victory);
            return Stop();
        }
        case EStep::Teardown:
            return false;
        }
        return false;
    }

private:
    enum class EStep { Join, Farmers, Ownership, Rally, Pickup, Delivery, Construction, Train, Army, Outpost, BaseAlert, Victory, Teardown };

    static bool AllClientsSeeSignal(const FEmpireTeamSignal& Signal)
    {
        int32 Observers = 0;
        for (const FWorldContext& Context : GEditor->GetWorldContexts())
        {
            if (auto* World = Context.World(); Context.WorldType == EWorldType::PIE && World && World->GetNetMode() == NM_Client)
            {
                const auto* State = World->GetGameState<AEmpireGameState>();
                const auto* Remote = State ? State->FindTeamSignal(Signal.Kind, Signal.SenderId) : nullptr;
                if (!Remote || !Remote->IsActive(State->Snapshot.ElapsedSeconds) || !Remote->Location.Equals(Signal.Location))
                {
                    return false;
                }
                ++Observers;
            }
        }
        return Observers == 4;
    }

    bool BeginGather(AEmpireGrayboxController& Issuer, UWorld& Orders)
    {
        Issue(Issuer, EEmpireWorldAction::Gather, FarmerId, WoodNode(Orders));
        return Next(EStep::Pickup, TEXT("wood carried by the farmer"));
    }

    bool Next(EStep NewStep, const TCHAR* Name)
    {
        Step = NewStep;
        StepName = Name;
        Deadline = FPlatformTime::Seconds() + 40.0;
        return false;
    }

    bool StopWithError(const TCHAR* Error)
    {
        Test.AddError(Error);
        return Stop();
    }

    bool Stop()
    {
        if (GEditor->IsPlaySessionRequestQueued())
        {
            GEditor->CancelRequestPlaySession();
        }
        if (GEditor->IsPlayingSessionInEditor())
        {
            GEditor->RequestEndPlayMap();
        }
        return Next(EStep::Teardown, TEXT("PIE teardown"));
    }

    FAutomationTestBase& Test;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    const bool bNetworked;
    TSharedRef<TOptional<EEmpireCommandResult>> RejectedOrder = MakeShared<TOptional<EEmpireCommandResult>>();
    EStep Step = EStep::Join;
    const TCHAR* StepName = TEXT("graybox lobby");
    double Deadline = FPlatformTime::Seconds() + 60.0;
    FVector InitialPosition = FVector::ZeroVector;
    FVector PlotPosition = FVector::ZeroVector;
    int32 FarmerId = 0;
    int32 InitialWood = 0;
    int32 InitialNodeAmount = 0;
    int32 Carried = 0;
    int32 BuildingId = 0;
    int32 SoldierId = 0;
    bool bSawDelivery = false;
    bool bSawCombat = false;
};

bool RunGraybox(FAutomationTestBase& Test, bool bNetworked)
{
    if (!GEditor || GEditor->IsPlaySessionInProgress())
    {
        Test.AddError(TEXT("Run this test without an active Play In Editor session."));
        return false;
    }

    TStrongObjectPtr<ULevelEditorPlaySettings> Settings(NewObject<ULevelEditorPlaySettings>());
    Settings->SetPlayNetMode(bNetworked ? EPlayNetMode::PIE_ListenServer : EPlayNetMode::PIE_Standalone);
    Settings->SetRunUnderOneProcess(true);
    Settings->SetPlayNumberOfClients(bNetworked ? 5 : 1);
    Settings->bLaunchSeparateServer = false;
    Settings->NetworkEmulationSettings.bIsNetworkEmulationEnabled = false;

    FRequestPlaySessionParams Request;
    Request.EditorPlaySettings = Settings.Get();
    Request.GlobalMapOverride = TEXT("/Engine/Maps/Entry");
    Request.bAllowOnlineSubsystem = false;
    GEditor->RequestPlaySession(Request);
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FPlayEmpireGraybox>(Test, MoveTemp(Settings), bNetworked));
    return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEmpireGrayboxPlaythrough, "EmpireDota.Editor.GrayboxPlaythrough",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEmpireGrayboxPlaythrough::RunTest(const FString&)
{
    return RunGraybox(*this, false);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEmpireGrayboxCoop, "EmpireDota.Editor.GrayboxCoop",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEmpireGrayboxCoop::RunTest(const FString&)
{
    return RunGraybox(*this, true);
}

#endif
