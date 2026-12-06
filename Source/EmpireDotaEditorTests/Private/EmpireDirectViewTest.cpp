#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraTypes.h"
#include "Editor.h"
#include "EmpireGameState.h"
#include "EmpireTwoSeatTestMode.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/EmpireGrayboxPiece.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
AEmpireGrayboxPiece* Piece(UWorld& World, EEmpirePieceKind Kind, int32 RuleId = 0)
{
    for (TActorIterator<AEmpireGrayboxPiece> It(&World); It; ++It)
    {
        const auto& State = It->GetPiece();
        if (!It->IsActorBeingDestroyed() && State.Kind == Kind && (RuleId == 0 || State.RuleId == RuleId))
        {
            return *It;
        }
    }
    return nullptr;
}

void Ready(AEmpireGrayboxController& Player, EEmpireFacility Seat, EEmpireUnitType Troop)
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

void Order(AEmpireGrayboxController& Player, int32 UnitId, EEmpireWorldAction Action, FIntPoint Destination,
    AEmpireGrayboxPiece* Target = nullptr, EEmpireFacility Facility = EEmpireFacility::None)
{
    FEmpireWorldOrder Command;
    Command.Action = Action;
    Command.UnitIds.Add(UnitId);
    Command.Destination = Destination;
    Command.Target = Target;
    Command.Facility = Facility;
    Player.ServerIssueWorldOrder(Command);
}

class FDirectPlaythrough final : public IAutomationLatentCommand
{
public:
    FDirectPlaythrough(FAutomationTestBase& InTest, TStrongObjectPtr<ULevelEditorPlaySettings> InSettings)
        : Test(InTest), Settings(MoveTemp(InSettings)) {}

    bool Update() override
    {
        if (Step == EStep::Done)
        {
            return !GEditor->IsPlaySessionInProgress();
        }
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Direct-view test timed out at stage %d."), static_cast<int32>(Step)));
            return Stop();
        }
        if (Step == EStep::Join)
        {
            for (const FWorldContext& Context : GEditor->GetWorldContexts())
            {
                if (auto* World = Context.World(); World && Context.WorldType == EWorldType::PIE)
                {
                    if (auto* Player = Cast<AEmpireGrayboxController>(World->GetFirstPlayerController()))
                    {
                        if (World->GetNetMode() == NM_ListenServer) { Host = Player; }
                        if (World->GetNetMode() == NM_Client) { Peer = Player; }
                    }
                }
            }
            const auto* State = Host.IsValid() ? Host->GetWorld()->GetGameState<AEmpireGameState>() : nullptr;
            if (!Peer.IsValid() || !State || State->Snapshot.Players.Num() != 2 || Peer->GetMatchPlayerId() <= 0)
            {
                return false;
            }
            if (!Expect(TEXT("Listen test uses the two-seat profile"), State->Snapshot.RequiredPlayers == 2))
            {
                return Stop();
            }
            Host->GetWorld()->GetWorldSettings()->SetTimeDilation(3.0f);
            Ready(*Host, EEmpireFacility::ArcheryRange, EEmpireUnitType::Archer);
            Ready(*Peer, EEmpireFacility::Barracks, EEmpireUnitType::Swordsman);
            Step = EStep::Foreign;
            return false;
        }
        if (!Host.IsValid() || !Peer.IsValid())
        {
            Test.AddError(TEXT("A test peer disconnected unexpectedly."));
            return Stop();
        }
        UWorld& Server = *Host->GetWorld();
        UWorld& Client = *Peer->GetWorld();
        const auto& View = Server.GetGameState<AEmpireGameState>()->Snapshot;
        const auto& ClientView = Client.GetGameState<AEmpireGameState>()->Snapshot;
        const double Now = Server.GetTimeSeconds();
        switch (Step)
        {
        case EStep::Foreign:
        {
            if (ClientView.Phase != EEmpireMatchPhase::InProgress) { return false; }
            for (const auto& Seat : View.Players)
            {
                if (Seat.PlayerId == Host->GetMatchPlayerId()) { HostFarmer = Seat.FarmerId; }
                if (Seat.PlayerId == Peer->GetMatchPlayerId()) { Farmer = Seat.FarmerId; }
            }
            auto* Other = Piece(Client, EEmpirePieceKind::FriendlyUnit, HostFarmer);
            auto* Body = Piece(Server, EEmpirePieceKind::FriendlyUnit, Farmer);
            if (Farmer <= 0 || HostFarmer <= 0 || !Body || !Other) { return false; }
            if (!Expect(TEXT("Local camera rejects teammate's farmer"), !Peer->EnterDirectView(Other))) { return Stop(); }
            InitialPosition = Body->GetActorLocation();
            Host->ServerSetDirectView(1, Farmer);
            Host->ServerSteerDirect(1, FVector2D(0, 1));
            Start = Now;
            Step = EStep::Enter;
            return false;
        }
        case EStep::Enter:
        {
            if (Now - Start < 0.6) { return false; }
            auto* Body = Piece(Server, EEmpirePieceKind::FriendlyUnit, Farmer);
            auto* Local = Piece(Client, EEmpirePieceKind::FriendlyUnit, Farmer);
            AEmpireGrayboxPiece* Wood = nullptr;
            for (TActorIterator<AEmpireGrayboxPiece> It(&Client); It; ++It)
            {
                if (It->GetPiece().Resource == EEmpireResourceKind::Wood) { Wood = *It; break; }
            }
            if (!Body || !Local || !Wood) { return false; }
            if (!Expect(TEXT("Server rejects steering a teammate's farmer"), Body->GetActorLocation() == InitialPosition))
            {
                return Stop();
            }
            InitialWood = View.Available.Wood;
            FMinimalViewInfo Camera;
            Peer->CalcCamera(0, Camera);
            CommandCamera = Camera.Location;
            Order(*Peer, Farmer, EEmpireWorldAction::Gather, {}, Wood);
            if (!Expect(TEXT("Peer enters first person with its own farmer"), Peer->EnterDirectView(Local))) { return Stop(); }
            Peer->CalcCamera(0, Camera);
            if (!Expect(TEXT("Direct camera is bound to the selected body"), Camera.FOV == 85 &&
                FVector::Dist2D(Camera.Location, Local->GetActorLocation()) < 2)) { return Stop(); }
            Order(*Host, HostFarmer, EEmpireWorldAction::Move, {-12, 3});
            Step = EStep::Gather;
            return false;
        }
        case EStep::Gather:
        {
            auto* HostBody = Piece(Server, EEmpirePieceKind::FriendlyUnit, HostFarmer);
            if (!HostBody || FVector::Dist2D(HostBody->GetActorLocation(), FVector(-2160, 540, 0)) > 40 ||
                View.Available.Wood <= InitialWood) { return false; }
            if (!Expect(TEXT("Existing gather order and the host's movement continue in direct view"),
                Peer->GetDirectViewUnit() != nullptr)) { return Stop(); }
            auto* Body = Piece(Server, EEmpirePieceKind::FriendlyUnit, Farmer);
            if (!Body) { return false; }
            InitialPosition = Body->GetActorLocation();
            const FVector Outward = (InitialPosition - FVector(-1800, 0, 0)).GetSafeNormal2D();
            Peer->ServerSteerDirect(1, FVector2D(Outward.X, Outward.Y));
            Start = Now;
            Step = EStep::Lease;
            return false;
        }
        case EStep::Lease:
        {
            auto* Body = Piece(Server, EEmpirePieceKind::FriendlyUnit, Farmer);
            if (!Body || Now - Start < 0.9) { return false; }
            const double Moved = FVector::Dist2D(Body->GetActorLocation(), InitialPosition);
            if (!Expect(TEXT("A single steering sample moves the body at bounded speed then expires"), Moved > 30 && Moved < 285))
            {
                return Stop();
            }
            InitialPosition = Body->GetActorLocation();
            Peer->ExitDirectView();
            FMinimalViewInfo Camera;
            Peer->CalcCamera(0, Camera);
            if (!Expect(TEXT("Exiting restores the original RTS camera"), Camera.FOV == 60 &&
                Camera.Location == CommandCamera)) { return Stop(); }
            Peer->ServerSteerDirect(1, FVector2D(0, -1));
            Start = Now;
            Step = EStep::Construct;
            return false;
        }
        case EStep::Construct:
        {
            auto* Plot = Piece(Client, EEmpirePieceKind::Plot);
            auto* Body = Piece(Server, EEmpirePieceKind::FriendlyUnit, Farmer);
            if (!Plot || !Body || Now - Start < 0.65) { return false; }
            if (!Expect(TEXT("A released or expired input does not keep moving"), Body->GetActorLocation() == InitialPosition))
            {
                return Stop();
            }
            Order(*Peer, Farmer, EEmpireWorldAction::Construct, {}, Plot, EEmpireFacility::Barracks);
            Step = EStep::Train;
            return false;
        }
        case EStep::Train:
            for (const auto& Building : ClientView.Buildings)
            {
                if (Building.Type == EEmpireFacility::Barracks && Building.ConstructionSeconds == 0)
                {
                    FEmpireCommand Command;
                    Command.Kind = EEmpireCommandKind::Train;
                    Command.BuildingId = Building.BuildingId;
                    Command.Troop = EEmpireUnitType::Swordsman;
                    Peer->ServerSubmitCommand(Command);
                    Step = EStep::March;
                    break;
                }
            }
            return false;
        case EStep::March:
            for (const auto& Unit : ClientView.Units)
            {
                if (Unit.Type == EEmpireUnitType::Swordsman && Piece(Client, EEmpirePieceKind::FriendlyUnit, Unit.UnitId))
                {
                    Soldier = Unit.UnitId;
                    Order(*Peer, Soldier, EEmpireWorldAction::Move, {2, 0});
                    Peer->OnWorldOrderResolved().AddLambda([Results = Results](EEmpireWorldAction Action, EEmpireCommandResult Result)
                    {
                        if (Action == EEmpireWorldAction::Attack) { Results->Add(Result); }
                    });
                    Step = EStep::Range;
                    break;
                }
            }
            return false;
        case EStep::Range:
        case EStep::Strike:
        {
            auto* SoldierBody = Piece(Client, EEmpirePieceKind::FriendlyUnit, Soldier);
            auto* Tower = Piece(Client, EEmpirePieceKind::Outpost);
            const bool bInRange = Step == EStep::Strike;
            if (!SoldierBody || !Tower ||
                FVector::Dist2D(SoldierBody->GetActorLocation(), FVector(bInRange ? 540 : 360, 0, 0)) > 34) { return false; }
            if (!bInRange && !Expect(TEXT("Peer can switch into a different owned unit"), Peer->EnterDirectView(SoldierBody)))
            {
                return Stop();
            }
            FMinimalViewInfo Camera;
            Peer->CalcCamera(0, Camera);
            const FVector Aim = (Tower->GetActorLocation() + FVector(0, 0, 85) - Camera.Location).GetSafeNormal();
            Peer->ServerAimDirect(2, Aim);
            if (bInRange) { Peer->ServerAimDirect(2, Aim); }
            Step = bInRange ? EStep::Impact : EStep::Approach;
            return false;
        }
        case EStep::Approach:
            if (Results->Num() == 0) { return false; }
            if (!Expect(TEXT("First-person aim cannot hit a tower outside melee range"),
                (*Results)[0] == EEmpireCommandResult::InvalidTarget)) { return Stop(); }
            Order(*Peer, Soldier, EEmpireWorldAction::Move, {3, 0});
            Step = EStep::Strike;
            return false;
        case EStep::Impact:
        {
            if (Results->Num() < 3) { return false; }
            const auto* Tower = Piece(Server, EEmpirePieceKind::Outpost);
            if (!Expect(TEXT("The hit uses standard sword damage; immediate repeat obeys cooldown"),
                Tower && Tower->GetPiece().MaxHealth - Tower->GetPiece().Health == 24 &&
                (*Results)[1] == EEmpireCommandResult::Accepted && (*Results)[2] == EEmpireCommandResult::Busy))
            {
                return Stop();
            }
            Step = EStep::Death;
            return false;
        }
        case EStep::Death:
        {
            if (Piece(Server, EEmpirePieceKind::FriendlyUnit, Soldier) ||
                Piece(Client, EEmpirePieceKind::FriendlyUnit, Soldier)) { return false; }
            FMinimalViewInfo Camera;
            Peer->CalcCamera(0, Camera);
            if (Peer->GetDirectViewUnit() || !Peer->bShowMouseCursor) { return false; }
            Expect(TEXT("Outpost killed the body; peer automatically restored the RTS view"), Camera.FOV == 60);
            return Stop();
        }
        default: return false;
        }
    }

private:
    enum class EStep { Join, Foreign, Enter, Gather, Lease, Construct, Train, March, Range, Approach, Strike, Impact, Death, Done };
    bool Expect(const TCHAR* What, bool Success) { return Test.TestTrue(What, Success); }

    bool Stop()
    {
        if (GEditor->IsPlaySessionRequestQueued()) { GEditor->CancelRequestPlaySession(); }
        if (GEditor->IsPlayingSessionInEditor()) { GEditor->RequestEndPlayMap(); }
        Step = EStep::Done;
        return false;
    }

    FAutomationTestBase& Test;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TWeakObjectPtr<AEmpireGrayboxController> Host;
    TWeakObjectPtr<AEmpireGrayboxController> Peer;
    TSharedRef<TArray<EEmpireCommandResult>> Results = MakeShared<TArray<EEmpireCommandResult>>();
    double Deadline = FPlatformTime::Seconds() + 105.0;
    double Start = 0.0;
    EStep Step = EStep::Join;
    int32 Farmer = 0;
    int32 HostFarmer = 0;
    int32 Soldier = 0;
    int32 InitialWood = 0;
    FVector CommandCamera = FVector::ZeroVector;
    FVector InitialPosition = FVector::ZeroVector;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEmpireDirectViewTest, "EmpireDota.Editor.DirectView",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEmpireDirectViewTest::RunTest(const FString&)
{
    if (!GEditor || GEditor->IsPlaySessionInProgress())
    {
        AddError(TEXT("Run without an active Play In Editor session."));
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
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDirectPlaythrough>(*this, MoveTemp(Settings)));
    return true;
}

#endif
