#if WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "EmpireGameState.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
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
constexpr int32 Barracks = 0, Range = 1, Stable = 2, Workshop = 3, Castle = 4;
constexpr double CellSize = 180.0;
constexpr int32 FirstRaid = 300;

FVector Field(FIntPoint Cell)
{
    return FVector(Cell.X * CellSize, Cell.Y * CellSize, 0);
}

int32 CellDistance(const FVector& A, const FVector& B)
{
    return FMath::Abs(FMath::RoundToInt(A.X / CellSize) - FMath::RoundToInt(B.X / CellSize)) +
        FMath::Abs(FMath::RoundToInt(A.Y / CellSize) - FMath::RoundToInt(B.Y / CellSize));
}

template <typename Predicate>
AEmpireGrayboxPiece* FindPiece(UWorld& World, EEmpirePieceKind Kind, Predicate Matches)
{
    // The latent command inspects all PIE worlds from outside the active viewport/level collection.
    for (TActorIterator<AEmpireGrayboxPiece> It(&World, AEmpireGrayboxPiece::StaticClass(),
        EActorIteratorFlags::SkipPendingKill); It; ++It)
    {
        if (It->GetPiece().Kind == Kind && Matches(**It))
        {
            return *It;
        }
    }
    return nullptr;
}

AEmpireGrayboxPiece* FindPiece(UWorld& World, EEmpirePieceKind Kind, int32 RuleId = 0)
{
    return FindPiece(World, Kind, [RuleId](const auto& Piece)
        { return RuleId == 0 || Piece.GetPiece().RuleId == RuleId; });
}

void Train(AEmpireGrayboxController& Player, int32 Building, EEmpireUnitType Troop)
{
    FEmpireCommand Command;
    Command.Kind = EEmpireCommandKind::Train;
    Command.BuildingId = Building;
    Command.Troop = Troop;
    Player.ServerSubmitCommand(Command);
}

void Issue(AEmpireGrayboxController& Player, EEmpireWorldAction Action, int32 Unit,
    AEmpireGrayboxPiece* Target = nullptr, FIntPoint Destination = FIntPoint::ZeroValue,
    EEmpireFacility Facility = EEmpireFacility::None)
{
    FEmpireWorldOrder Order;
    Order.Action = Action;
    Order.UnitIds.Add(Unit);
    Order.Target = Target;
    Order.Destination = Destination;
    Order.Facility = Facility;
    Player.ServerIssueWorldOrder(Order);
}

class FFiveSeatGraybox final : public IAutomationLatentCommand
{
public:
    FFiveSeatGraybox(FAutomationTestBase& InTest, TStrongObjectPtr<ULevelEditorPlaySettings> InSettings)
        : Test(InTest), Settings(MoveTemp(InSettings))
    {
        Seats[Barracks].SecondTroop = EEmpireUnitType::Spearman;
    }

    bool Update() override
    {
        if (Step == EStep::Teardown && !GEditor->IsPlaySessionInProgress())
        {
            return true;
        }
        if (FPlatformTime::Seconds() > Deadline)
        {
            const auto* State = Authority.IsValid() ? Authority->GetGameState<AEmpireGameState>() : nullptr;
            Test.AddError(FString::Printf(TEXT("Five-seat graybox timed out waiting for %s (match second %d)."),
                StepName, State ? State->Snapshot.ElapsedSeconds : -1));
            ReportPeers();
            return Step == EStep::Teardown ? true : Stop();
        }
        if (Step == EStep::Teardown)
        {
            return false;
        }
        if (Step == EStep::Join)
        {
            return Join();
        }
        const auto* Server = Authority.IsValid() ? Authority->GetGameState<AEmpireGameState>() : nullptr;
        if (!Server)
        {
            return false;
        }
        if (Server->Snapshot.Phase == EEmpireMatchPhase::Defeat)
        {
            Test.AddError(FString::Printf(TEXT("Friendly base fell before %s at %ds."), StepName, Server->Snapshot.ElapsedSeconds));
            ReportPeers();
            return Stop();
        }
        for (const FSeat& Seat : Seats)
        {
            if (!Seat.Player.IsValid() || !Seat.World().GetGameState<AEmpireGameState>())
            {
                return false;
            }
        }
        if (Server->Snapshot.ElapsedSeconds < FirstRaid && FindPiece(*Authority, EEmpirePieceKind::EnemyUnit,
            [](const AEmpireGrayboxPiece& Piece) { return Piece.GetPiece().EnemyRole == EEmpireEnemyRole::Cavalry; }))
        {
            return Fail(TEXT("The five-seat lobby spawned a mounted raider before the official first raid."));
        }

        switch (Step)
        {
        case EStep::LobbyReady: return StartFromHost(*Server);
        case EStep::Farmers: return SeeFarmers();
        case EStep::Rally: return BeginOpening(*Server);
        case EStep::Opening: return FieldFirstTroops(*Server);
        case EStep::Setback: return WaitForSetback(*Server);
        case EStep::Reinforce: return Reinforce(*Server);
        case EStep::EscortOrders: return OrderEscort();
        case EStep::Warning: return WaitForWarning(*Server);
        case EStep::Raid: return RespondToRaid(*Server);
        case EStep::Defense: return ClearRaid(*Server);
        case EStep::Outpost: return TakeOutpost(*Server);
        case EStep::Victory: return VerifyVictory(*Server);
        default: return false;
        }
    }

private:
    enum class EStep { Join, LobbyReady, Farmers, Rally, Opening, Setback, Reinforce, EscortOrders, Warning, Raid,
        Defense, Outpost, Victory, Teardown };

    struct FSeat
    {
        EEmpireFacility Facility;
        EEmpireUnitType Troop;
        FIntPoint Plot;
        FIntPoint Hold;
        EEmpireResourceKind Resource = EEmpireResourceKind::None;
        TWeakObjectPtr<AEmpireGrayboxController> Player;
        int32 Farmer = 0;
        int32 Building = 0;
        int32 Soldier = 0;
        int32 BuildSecond = -1;
        int32 FirstTroopSecond = -1;
        bool bTraining = false;
        bool bDispatched = false;
        EEmpireUnitType SecondTroop = EEmpireUnitType::None;
        int32 SecondSoldier = 0;
        int32 SecondTroopSecond = -1;
        bool bSecondTraining = false;
        bool bSecondDispatched = false;

        UWorld& World() const { return *Player->GetWorld(); }
        const AEmpireGameState& State() const { return *World().GetGameState<AEmpireGameState>(); }
        int32 Id() const { return Player->GetMatchPlayerId(); }
    };

    bool Join()
    {
        AEmpireGrayboxController* Host = nullptr;
        TArray<AEmpireGrayboxController*> Peers;
        for (const FWorldContext& Context : GEditor->GetWorldContexts())
        {
            auto* World = Context.World();
            if (!World || Context.WorldType != EWorldType::PIE)
            {
                continue;
            }
            auto* Player = Cast<AEmpireGrayboxController>(World->GetFirstPlayerController());
            const auto* State = World->GetGameState<AEmpireGameState>();
            if (!Player || !Player->IsLocalController() || Player->GetMatchPlayerId() == 0 ||
                !State || State->Snapshot.Players.Num() != UE_ARRAY_COUNT(Seats) ||
                !FindPiece(*World, EEmpirePieceKind::Outpost))
            {
                return false;
            }
            if (World->GetNetMode() == NM_ListenServer)
            {
                Host = Player;
                Authority = World;
            }
            else if (World->GetNetMode() == NM_Client)
            {
                Peers.Add(Player);
            }
        }
        if (!Host || Peers.Num() != 4)
        {
            return false;
        }
        const auto* Mode = Authority->GetAuthGameMode<AEmpireGrayboxGameMode>();
        if (!Test.TestTrue(TEXT("A normal listen lobby selects the five-seat scenario"), Mode && Mode->UsesFiveSeatScenario()))
        {
            return Stop();
        }
        int32 Peer = 0;
        TSet<int32> Ids;
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Seats); ++Index)
        {
            auto& Seat = Seats[Index];
            Seat.Player = Index == Stable ? Host : Peers[Peer++];
            if (!Test.TestTrue(TEXT("Every seat has a distinct owning host/client and sees a five-player lobby"),
                !Ids.Contains(Seat.Id()) && Seat.State().Snapshot.RequiredPlayers == 5 &&
                Seat.Player->HasAuthority() == (Index == Stable)))
            {
                return Stop();
            }
            Ids.Add(Seat.Id());
        }

        auto& BarracksPlayer = *Seats[Barracks].Player;
        BarracksPlayer.OnWorldOrderResolved().AddLambda([Replies = Replies](EEmpireWorldAction Action, EEmpireCommandResult Reply)
        {
            if ((Action == EEmpireWorldAction::Move && Replies->IsEmpty()) || Action == EEmpireWorldAction::Escort)
            {
                Replies->Add(Reply);
            }
        });
        BarracksPlayer.ServerPlaceRallyMarker({0, -1});
        for (const FSeat& Seat : Seats)
        {
            FEmpireCommand Command;
            Command.Kind = EEmpireCommandKind::ChooseLoadout;
            Command.Seat = Seat.Facility;
            Seat.Player->ServerSubmitCommand(Command);
            if (!Seat.Player->HasAuthority())
            {
                Command.Kind = EEmpireCommandKind::SetReady;
                Command.bReady = true;
                Seat.Player->ServerSubmitCommand(Command);
            }
        }
        return Next(EStep::LobbyReady, TEXT("all remote ready commands in the listen server lobby"), 12.0);
    }

    bool StartFromHost(const AEmpireGameState& Server)
    {
        const auto Ready = [&Server](int32 Id)
        {
            return Server.Snapshot.Players.ContainsByPredicate([Id](const auto& Seat)
                { return Seat.PlayerId == Id && Seat.bReady; });
        };
        for (const FSeat& Seat : Seats)
        {
            if (!Seat.Player->HasAuthority() && !Ready(Seat.Id()))
            {
                return false;
            }
        }
        FEmpireCommand Command;
        Command.Kind = EEmpireCommandKind::SetReady;
        Command.bReady = true;
        Seats[Stable].Player->ServerSubmitCommand(Command);
        return Next(EStep::Farmers, TEXT("five physical farmers in all owning views"), 12.0);
    }

    void ReportPeers()
    {
        for (const FSeat& Seat : Seats)
        {
            const auto* State = Seat.Player.IsValid() ? Seat.World().GetGameState<AEmpireGameState>() : nullptr;
            if (!State)
            {
                continue;
            }
            FString Visible;
            for (TActorIterator<AEmpireGrayboxPiece> It(&Seat.World(), AEmpireGrayboxPiece::StaticClass(),
                EActorIteratorFlags::SkipPendingKill); It; ++It)
            {
                const auto& Piece = It->GetPiece();
                if (Piece.Kind == EEmpirePieceKind::FriendlyUnit || Piece.Kind == EEmpirePieceKind::None)
                {
                    Visible += FString::Printf(TEXT(" %d:%d@%s"), Piece.RuleId, Piece.Health, *It->GetActorLocation().ToCompactString());
                }
            }
            const auto& View = State->Snapshot;
            Test.AddInfo(FString::Printf(TEXT("P%d %s: phase %s, time %d, snapshot %d units, pieces%s"),
                Seat.Id(), *UEnum::GetValueAsString(Seat.Troop), *UEnum::GetValueAsString(View.Phase),
                View.ElapsedSeconds, View.Units.Num(), *Visible));
        }
        if (Step == EStep::Farmers && Authority.IsValid() && Authority->GetNetDriver())
        {
            for (const auto& Connection : Authority->GetNetDriver()->ClientConnections)
            {
                FString ChannelIds;
                for (TActorIterator<AEmpireGrayboxPiece> It(Authority.Get()); It; ++It)
                {
                    if (It->GetPiece().Kind == EEmpirePieceKind::FriendlyUnit && Connection->FindActorChannelRef(*It))
                    {
                        ChannelIds += FString::Printf(TEXT(" %d"), It->GetPiece().RuleId);
                    }
                }
                const auto* PC = Cast<AEmpireGrayboxController>(Connection->PlayerController);
                Test.AddInfo(FString::Printf(TEXT("Server opens unit channels to P%d for:%s"),
                    PC ? PC->GetMatchPlayerId() : 0, *ChannelIds));
            }
        }
    }

    bool SeeFarmers()
    {
        for (FSeat& Seat : Seats)
        {
            const auto& View = Seat.State().Snapshot;
            if (View.Phase != EEmpireMatchPhase::InProgress || View.Units.Num() != UE_ARRAY_COUNT(Seats))
            {
                return false;
            }
            for (const auto& Player : View.Players)
            {
                const auto* Body = Player.FarmerId > 0
                    ? FindPiece(Seat.World(), EEmpirePieceKind::FriendlyUnit, Player.FarmerId) : nullptr;
                if (!Body)
                {
                    return false;
                }
                if (!Test.TestTrue(TEXT("A physical farmer replicates to each peer with its correct owner"),
                    Body->GetPiece().PlayerId == Player.PlayerId && Body->GetPiece().Unit == EEmpireUnitType::Farmer))
                {
                    return Stop();
                }
                if (Player.PlayerId == Seat.Id())
                {
                    Seat.Farmer = Player.FarmerId;
                }
            }
        }
        Authority->GetWorldSettings()->SetTimeDilation(8.0f);
        auto& Player = *Seats[Barracks].Player;
        Issue(Player, EEmpireWorldAction::Move, Seats[Stable].Farmer, nullptr, {-12, 1});
        Player.ServerPlaceRallyMarker({10000, 10000});
        Player.ServerPlaceRallyMarker(FIntPoint::ZeroValue);
        Player.ServerPlaceRallyMarker({1, 0});
        return Next(EStep::Rally, TEXT("cross-owner rejection and the one valid rally on every peer"));
    }

    bool EveryoneSeesSignal(const FEmpireTeamSignal& Expected) const
    {
        for (const FSeat& Seat : Seats)
        {
            const auto& State = Seat.State();
            const auto* Signal = State.FindTeamSignal(Expected.Kind, Expected.SenderId);
            if (!Signal || !Signal->IsActive(State.Snapshot.ElapsedSeconds) || Signal->Location != Expected.Location ||
                Signal->PublishedSecond != Expected.PublishedSecond || Signal->ExpiresAtSecond != Expected.ExpiresAtSecond)
            {
                return false;
            }
        }
        return true;
    }

    bool BeginOpening(const AEmpireGameState& Server)
    {
        const auto* Rally = Server.FindTeamSignal(EEmpireTeamSignalKind::Rally, Seats[Barracks].Id());
        if (Replies->IsEmpty() || !Rally || !EveryoneSeesSignal(*Rally))
        {
            return false;
        }
        if (!Test.TestTrue(TEXT("Real client cannot move another seat's farmer"), (*Replies)[0] == EEmpireCommandResult::NotOwned) ||
            !Test.TestTrue(TEXT("The valid rally survives the lobby request, invalid cell and immediate duplicate"),
                Server.GetTeamSignals().Num() == 1 && Rally->Location.IsNearlyZero() &&
                Rally->ExpiresAtSecond - Rally->PublishedSecond == 12))
        {
            return Stop();
        }
        for (const auto& Seat : Seats)
        {
            auto* Plot = FindPiece(Seat.World(), EEmpirePieceKind::Plot, [&Seat](const auto& Piece)
                { return Piece.GetActorLocation().Equals(Field(Seat.Plot)); });
            if (!Plot)
            {
                return Fail(TEXT("One of the five opening plots was not replicated."));
            }
            Issue(*Seat.Player, EEmpireWorldAction::Construct, Seat.Farmer, Plot, FIntPoint::ZeroValue, Seat.Facility);
        }
        return Next(EStep::Opening, TEXT("all five opening buildings, troop spawns and deployments"));
    }

    bool FieldFirstTroops(const AEmpireGameState& Server)
    {
        using enum EEmpirePieceKind;
        const auto& View = Server.Snapshot;
        for (FSeat& Seat : Seats)
        {
            const auto* Building = View.Buildings.FindByPredicate([&Seat](const auto& B) { return B.Type == Seat.Facility; });
            if (!Building)
            {
                continue;
            }
            if (Seat.Building == 0)
            {
                if (!Test.TestEqual(TEXT("Each first facility was built by its assigned seat's own physical farmer"),
                    Building->BuilderId, Seat.Farmer))
                {
                    return Stop();
                }
                Seat.Building = Building->BuildingId;
                Seat.BuildSecond = View.ElapsedSeconds;
            }
            if (!Seat.bTraining)
            {
                const auto* Local = FindPiece(Seat.World(), Facility, Seat.Building);
                const auto* LocalBuilding = Seat.State().Snapshot.Buildings.FindByPredicate([&Seat](const auto& B)
                    { return B.BuildingId == Seat.Building; });
                if (!Local || Local->GetPiece().bConstructing || !LocalBuilding || LocalBuilding->ConstructionSeconds > 0)
                {
                    continue;
                }
                if (Seat.Resource != EEmpireResourceKind::None)
                {
                    auto* Node = FindPiece(Seat.World(), Resource, [&Seat](const auto& Piece)
                        { return Piece.GetPiece().Resource == Seat.Resource && Piece.GetActorLocation().X < 0; });
                    if (!Node)
                    {
                        return Fail(TEXT("An inner resource for the opening was not replicated."));
                    }
                    Issue(*Seat.Player, EEmpireWorldAction::Gather, Seat.Farmer, Node);
                }
                else if (Seat.Facility == EEmpireFacility::Workshop)
                {
                    // Field one forward farmer so the mounted raider can choose a local worker.
                    Issue(*Seat.Player, EEmpireWorldAction::Move, Seat.Farmer, nullptr, {-7, -1});
                }
                Train(*Seat.Player, Seat.Building, Seat.Troop);
                Seat.bTraining = true;
            }
            if (Seat.bTraining && Seat.SecondTroop != EEmpireUnitType::None && !Seat.bSecondTraining &&
                View.Available.Food >= 40 && View.Available.Wood >= 20)
            {
                // The first infantry is free; the second Barracks slot pays the spear cost.
                Train(*Seat.Player, Seat.Building, Seat.SecondTroop);
                Seat.bSecondTraining = true;
            }
            if (Seat.Soldier == 0)
            {
                const auto* Unit = View.Units.FindByPredicate([&Seat](const auto& U)
                    { return U.OwnerId == Seat.Id() && U.Type == Seat.Troop; });
                const auto* Body = Unit ? FindPiece(*Authority, FriendlyUnit, Unit->UnitId) : nullptr;
                if (Body)
                {
                    if (!Test.TestTrue(TEXT("The correct troop appears at its physical production building before the raid"),
                        Unit->SpawnBuildingId == Seat.Building && Body->GetPiece().PlayerId == Seat.Id() &&
                        FVector::Dist2D(Field(Seat.Plot), Body->GetActorLocation()) < 225.0 &&
                        View.ElapsedSeconds < FirstRaid))
                    {
                        return Stop();
                    }
                    Seat.Soldier = Unit->UnitId;
                    Seat.FirstTroopSecond = View.ElapsedSeconds;
                    Test.AddInfo(FString::Printf(TEXT("M1 P%d %s: first facility started %ds, first troop %ds."),
                        Seat.Id(), *UEnum::GetValueAsString(Seat.Troop), Seat.BuildSecond, Seat.FirstTroopSecond));
                }
            }
            if (Seat.SecondTroop != EEmpireUnitType::None && Seat.SecondSoldier == 0)
            {
                const auto* Unit = View.Units.FindByPredicate([&Seat](const auto& U)
                    { return U.OwnerId == Seat.Id() && U.Type == Seat.SecondTroop; });
                const auto* Body = Unit ? FindPiece(*Authority, FriendlyUnit, Unit->UnitId) : nullptr;
                if (Body)
                {
                    if (!Test.TestTrue(TEXT("The second infantry appears at the same barracks before the raid"),
                        Unit->SpawnBuildingId == Seat.Building && Body->GetPiece().PlayerId == Seat.Id() &&
                        FVector::Dist2D(Field(Seat.Plot), Body->GetActorLocation()) < 225.0 &&
                        View.ElapsedSeconds < FirstRaid))
                    {
                        return Stop();
                    }
                    Seat.SecondSoldier = Unit->UnitId;
                    Seat.SecondTroopSecond = View.ElapsedSeconds;
                    Test.AddInfo(FString::Printf(TEXT("M1 P%d %s: second infantry %ds."),
                        Seat.Id(), *UEnum::GetValueAsString(Seat.SecondTroop), Seat.SecondTroopSecond));
                }
            }
            if (!Seat.bDispatched && Seat.Soldier > 0)
            {
                const auto* Local = FindPiece(Seat.World(), FriendlyUnit, Seat.Soldier);
                if (Local && Local->GetPiece().PlayerId == Seat.Id() && Local->GetPiece().Unit == Seat.Troop)
                {
                    Issue(*Seat.Player, EEmpireWorldAction::Move, Seat.Soldier, nullptr, Seat.Hold);
                    Seat.bDispatched = true;
                }
            }
            if (Seat.SecondTroop != EEmpireUnitType::None && !Seat.bSecondDispatched && Seat.SecondSoldier > 0)
            {
                const auto* Local = FindPiece(Seat.World(), FriendlyUnit, Seat.SecondSoldier);
                if (Local && Local->GetPiece().PlayerId == Seat.Id() && Local->GetPiece().Unit == Seat.SecondTroop)
                {
                    Issue(*Seat.Player, EEmpireWorldAction::Move, Seat.SecondSoldier, nullptr, Seat.Hold);
                    Seat.bSecondDispatched = true;
                }
            }
        }
        for (const FSeat& Seat : Seats)
        {
            const auto* Body = Seat.bDispatched ? FindPiece(*Authority, FriendlyUnit, Seat.Soldier) : nullptr;
            const auto* Second = Seat.SecondTroop != EEmpireUnitType::None && Seat.bSecondDispatched
                ? FindPiece(*Authority, FriendlyUnit, Seat.SecondSoldier) : nullptr;
            const auto* Rally = Seat.State().FindTeamSignal(EEmpireTeamSignalKind::Rally, Seats[Barracks].Id());
            if (!Body || FVector::Dist2D(Body->GetActorLocation(), Field(Seat.Hold)) > 65.0 ||
                (Seat.SecondTroop != EEmpireUnitType::None &&
                    (!Second || FVector::Dist2D(Second->GetActorLocation(), Field(Seat.Hold)) > 65.0)) ||
                (Rally && Rally->IsActive(Seat.State().Snapshot.ElapsedSeconds)))
            {
                return false;
            }
        }
        if (!Test.TestTrue(TEXT("All five starters consumed their reserves without needing outside gold"),
            View.StarterReserve.Food == 0 && View.StarterReserve.Wood == 0 && View.StarterReserve.Gold == 0))
        {
            return Stop();
        }
        auto& Archer = Seats[Range];
        auto* Tower = FindPiece(Archer.World(), Outpost);
        if (!Tower)
        {
            return Fail(TEXT("The outpost was not replicated for the first attack."));
        }
        Issue(*Archer.Player, EEmpireWorldAction::Attack, Archer.Soldier, Tower);
        return Next(EStep::Setback, TEXT("a deliberately unsupported first push is repelled"));
    }

    bool WaitForSetback(const AEmpireGameState& Server)
    {
        const auto& Archer = Seats[Range];
        const auto& View = Server.Snapshot;
        if (View.Units.ContainsByPredicate([&Archer](const auto& U) { return U.UnitId == Archer.Soldier; }))
        {
            return false;
        }
        const auto* Tower = FindPiece(*Authority, EEmpirePieceKind::Outpost);
        const auto* OuterGold = FindPiece(*Authority, EEmpirePieceKind::Resource, [](const auto& Piece)
            { return Piece.GetPiece().Resource == EEmpireResourceKind::Gold && Piece.GetActorLocation().X > 0; });
        if (!Test.TestTrue(TEXT("A first military loss leaves the outpost standing and the match recoverable"),
            Tower && Tower->GetPiece().Health > 0 && View.Phase == EEmpireMatchPhase::InProgress &&
            OuterGold && OuterGold->GetPiece().ResourceLeft == 1600))
        {
            return Stop();
        }
        SetbackSecond = View.ElapsedSeconds;
        return Next(EStep::Reinforce, TEXT("replacement troops funded by inner deliveries"));
    }

    bool Reinforce(const AEmpireGameState& Server)
    {
        auto& Archer = Seats[Range];
        const auto& View = Server.Snapshot;
        if (!bReplacementOrdered)
        {
            if (View.Available.Wood < 35 || View.Available.Gold < 20)
            {
                return false;
            }
            Train(*Archer.Player, Archer.Building, Archer.Troop);
            bReplacementOrdered = true;
            return false;
        }

        const auto* Replacement = View.Units.FindByPredicate([&Archer](const auto& Unit)
            { return Unit.OwnerId == Archer.Id() && Unit.Type == Archer.Troop && Unit.UnitId != Archer.Soldier; });
        const auto* Body = Replacement ? FindPiece(Archer.World(), EEmpirePieceKind::FriendlyUnit, Replacement->UnitId) : nullptr;
        if (!Body)
        {
            return false;
        }
        if (!Test.TestEqual(TEXT("The same remote seat trained its replacement from the surviving range"),
            Replacement->SpawnBuildingId, Archer.Building))
        {
            return Stop();
        }
        Archer.Soldier = Replacement->UnitId;
        Issue(*Archer.Player, EEmpireWorldAction::Move, Archer.Soldier, nullptr, Archer.Hold);
        Test.AddInfo(FString::Printf(TEXT("M1 recovery: archer lost at %ds, inner-resource replacement at %ds (%ds)."),
            SetbackSecond, View.ElapsedSeconds, View.ElapsedSeconds - SetbackSecond));
        return ProbeEscort();
    }

    bool ProbeEscort()
    {
        auto& Player = *Seats[Barracks].Player;
        auto* Ram = FindPiece(*Player.GetWorld(), EEmpirePieceKind::FriendlyUnit, Seats[Workshop].Soldier);
        if (!Ram)
        {
            return Fail(TEXT("The ram was not visible to the remote Barracks seat."));
        }
        Issue(Player, EEmpireWorldAction::Escort, Seats[Castle].Soldier, Ram);
        Issue(Player, EEmpireWorldAction::Escort, Seats[Barracks].Soldier, Ram);
        return Next(EStep::EscortOrders, TEXT("escort ownership and unit-type validation"));
    }

    bool EscortRam()
    {
        auto& Guard = Seats[Castle];
        auto* Ram = FindPiece(Guard.World(), EEmpirePieceKind::FriendlyUnit, Seats[Workshop].Soldier);
        if (!Ram)
        {
            return false;
        }
        Issue(*Guard.Player, EEmpireWorldAction::Escort, Guard.Soldier, Ram);
        return true;
    }

    bool OrderEscort()
    {
        if (Replies->Num() < 3)
        {
            return false;
        }
        if (!Test.TestTrue(TEXT("An escort order cannot steal a Guard or use a non-Guard"),
            (*Replies)[1] == EEmpireCommandResult::NotOwned && (*Replies)[2] == EEmpireCommandResult::InvalidTarget))
        {
            return Stop();
        }
        if (!EscortRam())
        {
            return false;
        }
        Authority->GetWorldSettings()->SetTimeDilation(12.0f);
        return Next(EStep::Warning, TEXT("the official early warning and a Guard that follows its ally"));
    }

    bool WaitForWarning(const AEmpireGameState& Server)
    {
        using enum EEmpirePieceKind;
        const auto* Warning = Server.FindTeamSignal(EEmpireTeamSignalKind::RaidApproaching, 0);
        if (!Warning || !EveryoneSeesSignal(*Warning))
        {
            return false;
        }
        const auto* Home = FindPiece(*Authority, FriendlyBase);
        const auto* Guard = FindPiece(*Authority, FriendlyUnit, Seats[Castle].Soldier);
        const auto* Ram = FindPiece(*Authority, FriendlyUnit, Seats[Workshop].Soldier);
        const auto* ReplicatedGuard = FindPiece(Seats[Workshop].World(), FriendlyUnit, Seats[Castle].Soldier);
        if (!Test.TestTrue(TEXT("A server warning points to the main crossing for 30 seconds before launch, without damage"),
            Warning->PublishedSecond == 270 && Warning->ExpiresAtSecond == FirstRaid &&
            Warning->Location.Equals(Field({-2, 0})) && !Server.FindTeamSignal(EEmpireTeamSignalKind::MainBaseUnderAttack, 0) &&
            Home && Home->GetPiece().Health == Home->GetPiece().MaxHealth) ||
            !Test.TestTrue(TEXT("The Castle peer's Guard physically followed the other peer's Ram and replicates the link"),
                Guard && Ram && ReplicatedGuard && ReplicatedGuard->GetPiece().EscortTargetId == Ram->GetPiece().RuleId &&
                CellDistance(Guard->GetActorLocation(), Ram->GetActorLocation()) <= 1))
        {
            return Stop();
        }

        Authority->GetWorldSettings()->SetTimeDilation(6.0f);
        LastRamHP = Ram->GetPiece().Health;
        LastGuardHP = Guard->GetPiece().Health;
        for (TActorIterator<AEmpireGrayboxPiece> It(Authority.Get()); It; ++It)
        {
            if (It->GetPiece().Kind == EnemyUnit)
            {
                Defenders.Add(*It);
            }
        }
        return Next(EStep::Raid, TEXT("the mixed raid, actual base alert and bounded Guard interception"));
    }

    bool SeeRaidLaunch(int32 Elapsed)
    {
        if (Elapsed < FirstRaid)
        {
            return false;
        }
        int32 Count = 0;
        for (TActorIterator<AEmpireGrayboxPiece> It(Authority.Get()); It; ++It)
        {
            if (It->GetPiece().Kind != EEmpirePieceKind::EnemyUnit || Defenders.Contains(*It))
            {
                continue;
            }
            const int32 Slot = static_cast<int32>(It->GetPiece().EnemyRole) - 1;
            if (Slot >= 0 && Slot < UE_ARRAY_COUNT(Raiders))
            {
                Raiders[Slot] = *It;
            }
            ++Count;
        }
        if (Count == 0)
        {
            return false;
        }
        if (!Test.TestTrue(TEXT("The first wave is exactly infantry, cavalry and archers about minute five"),
            Elapsed <= FirstRaid + 1 && Count == 3 && Raiders[0].IsValid() && Raiders[1].IsValid() && Raiders[2].IsValid()))
        {
            return Stop();
        }
        Test.AddInfo(FString::Printf(TEXT("M1 first warning 270s; first mixed raid observed at %ds."), Elapsed));
        bRaidLaunched = true;
        return true;
    }

    bool RespondToRaid(const AEmpireGameState& Server)
    {
        using enum EEmpirePieceKind;
        const auto& View = Server.Snapshot;
        if (!bRaidLaunched && !SeeRaidLaunch(View.ElapsedSeconds))
        {
            return false;
        }
        const auto* Home = FindPiece(*Authority, FriendlyBase);
        const auto* Ram = FindPiece(*Authority, FriendlyUnit, Seats[Workshop].Soldier);
        const auto* Guard = FindPiece(*Authority, FriendlyUnit, Seats[Castle].Soldier);
        const auto* Cavalry = Raiders[1].Get();
        if (!Home || !Ram || !Guard || !Cavalry || !Raiders[2].IsValid())
        {
            return Fail(TEXT("A participant in the first raid vanished before the planned defense."));
        }
        if (!bSawWorkerHit)
        {
            bSawWorkerHit = FindPiece(*Authority, FriendlyUnit, [Cavalry](const auto& Piece)
            {
                const auto& State = Piece.GetPiece();
                return State.Unit == EEmpireUnitType::Farmer && State.MaxHealth - State.Health == 20 &&
                    CellDistance(Cavalry->GetActorLocation(), Piece.GetActorLocation()) <= 1;
            }) != nullptr;
        }
        const int32 RamDamage = LastRamHP - Ram->GetPiece().Health;
        const int32 GuardDamage = LastGuardHP - Guard->GetPiece().Health;
        LastRamHP = Ram->GetPiece().Health;
        LastGuardHP = Guard->GetPiece().Health;
        if (!bSawProtectedShot && RamDamage == 10 && GuardDamage == 8 &&
            CellDistance(Raiders[2]->GetActorLocation(), Ram->GetActorLocation()) > 1)
        {
            bSawProtectedShot = true;
            Issue(*Seats[Castle].Player, EEmpireWorldAction::Move, Seats[Castle].Soldier, nullptr, {-6, 2});
        }
        else if (bSawProtectedShot && RamDamage == 18 && GuardDamage == 0 && Guard->GetPiece().EscortTargetId == 0)
        {
            bSawUnprotectedShot = true;
        }

        const auto* Alert = Server.FindTeamSignal(EEmpireTeamSignalKind::MainBaseUnderAttack, 0);
        if (Alert && Home->GetPiece().Health == Home->GetPiece().MaxHealth)
        {
            return Fail(TEXT("A base damage alert appeared before the base lost health."));
        }
        if (!bSawWorkerHit || !bSawUnprotectedShot || !Alert || !EveryoneSeesSignal(*Alert))
        {
            return false;
        }
        if (!Test.TestTrue(TEXT("Actual base damage sends a separate, time-limited alert to all seats"),
            Alert->Location.Equals(Home->GetActorLocation()) && Alert->PublishedSecond >= FirstRaid &&
            Alert->ExpiresAtSecond - Alert->PublishedSecond == 8))
        {
            return Stop();
        }
        for (const FSeat& Seat : Seats)
        {
            const auto* Old = Seat.State().FindTeamSignal(EEmpireTeamSignalKind::RaidApproaching, 0);
            if (!Test.TestTrue(TEXT("The earlier countdown has expired on the observing seat"),
                Old && !Old->IsActive(Seat.State().Snapshot.ElapsedSeconds)))
            {
                return Stop();
            }
        }
        auto* Mounted = LocalRaider(Seats[Barracks], 1);
        auto* BarracksMilitia = LocalRaider(Seats[Barracks], 0);
        auto* Militia = LocalRaider(Seats[Stable], 0);
        auto* RangeArcher = LocalRaider(Seats[Range], 2);
        if (!Mounted || !BarracksMilitia || !Militia || !RangeArcher || !EscortRam())
        {
            return false;
        }
        Test.AddInfo(FString::Printf(TEXT("M1 defense call at %ds: base %d HP; cavalry wounded a farmer; "
            "archer fired for 10+8 with escort, 18 after cancellation."),
            View.ElapsedSeconds, Home->GetPiece().Health));
        Issue(*Seats[Barracks].Player, EEmpireWorldAction::Attack, Seats[Barracks].SecondSoldier, Mounted);
        Issue(*Seats[Barracks].Player, EEmpireWorldAction::Attack, Seats[Barracks].Soldier, BarracksMilitia);
        Issue(*Seats[Stable].Player, EEmpireWorldAction::Attack, Seats[Stable].Soldier, Militia);
        Issue(*Seats[Range].Player, EEmpireWorldAction::Attack, Seats[Range].Soldier, RangeArcher);
        return Next(EStep::Defense, TEXT("the Barracks hit against cavalry and all three raiders defeated"));
    }

    AEmpireGrayboxPiece* LocalRaider(const FSeat& Seat, int32 Slot) const
    {
        const auto& Remote = *Raiders[Slot];
        return FindPiece(Seat.World(), EEmpirePieceKind::EnemyUnit, [&Remote](const auto& Piece)
        {
            return Piece.GetPiece().EnemyRole == Remote.GetPiece().EnemyRole &&
                FVector::Dist2D(Piece.GetActorLocation(), Remote.GetActorLocation()) < 3 * CellSize;
        });
    }

    bool ClearRaid(const AEmpireGameState& Server)
    {
        const auto* Cavalry = Raiders[1].Get();
        if (!bSawCavalryHit)
        {
            if (!Cavalry)
            {
                return Fail(TEXT("The first live hit on cavalry was not observed."));
            }
            const auto& State = Cavalry->GetPiece();
            const int32 Damage = State.MaxHealth - State.Health;
            if (Damage > 0)
            {
                if (!Test.TestEqual(TEXT("The Barracks spear's actual first hit uses the mounted matchup damage"),
                    Damage, 48))
                {
                    return Stop();
                }
                Test.AddInfo(FString::Printf(TEXT("M1 Barracks first hit on cavalry: %d damage."), Damage));
                bSawCavalryHit = true;
            }
        }
        if (Raiders[0].IsValid() || Raiders[1].IsValid() || Raiders[2].IsValid())
        {
            return false;
        }

        const auto* Home = FindPiece(*Authority, EEmpirePieceKind::FriendlyBase);
        const auto* Tower = FindPiece(*Authority, EEmpirePieceKind::Outpost);
        if (!Test.TestTrue(TEXT("Clearing the first raid keeps the main base alive and the match active"),
            Home && Home->GetPiece().Health > 0 && Tower && Server.Snapshot.Phase == EEmpireMatchPhase::InProgress))
        {
            return Stop();
        }
        Test.AddInfo(FString::Printf(TEXT("M1 first raid cleared at %ds, friendly base %d HP."),
            Server.Snapshot.ElapsedSeconds, Home->GetPiece().Health));
        OutpostStartHP = Tower->GetPiece().Health;
        if (!AttackStructure(EEmpirePieceKind::Outpost))
        {
            return Fail(TEXT("The surviving field army could not order the outpost attack."));
        }
        return Next(EStep::Outpost, TEXT("cooperative siege without premature victory"));
    }

    bool AttackStructure(EEmpirePieceKind Kind)
    {
        for (int32 Index = 0; Index < Castle; ++Index)
        {
            if (!FindPiece(Seats[Index].World(), Kind) || !FindPiece(*Authority, EEmpirePieceKind::FriendlyUnit, Seats[Index].Soldier))
            {
                return false;
            }
        }
        for (int32 Index = 0; Index < Castle; ++Index)
        {
            auto& Seat = Seats[Index];
            Issue(*Seat.Player, EEmpireWorldAction::Attack, Seat.Soldier, FindPiece(Seat.World(), Kind));
        }
        return true; // The Guard keeps escorting the siege.
    }

    bool TakeOutpost(const AEmpireGameState& Server)
    {
        const auto* Tower = FindPiece(*Authority, EEmpirePieceKind::Outpost);
        if (Tower)
        {
            bSawOutpostDamage |= Tower->GetPiece().Health < OutpostStartHP;
            return false;
        }
        const auto* Goal = FindPiece(*Authority, EEmpirePieceKind::EnemyBase);
        if (!Test.TestTrue(TEXT("Destroying an outpost by real damage does not win the game"),
            bSawOutpostDamage && Goal && Goal->GetPiece().Health == Goal->GetPiece().MaxHealth &&
            Server.Snapshot.Phase == EEmpireMatchPhase::InProgress))
        {
            return Stop();
        }
        Test.AddInfo(FString::Printf(TEXT("M1 outpost destroyed at %ds."), Server.Snapshot.ElapsedSeconds));
        if (!AttackStructure(EEmpirePieceKind::EnemyBase))
        {
            return Fail(TEXT("The surviving field army could not order the enemy base attack."));
        }
        return Next(EStep::Victory, TEXT("zero enemy base HP and verified victory on every seat"));
    }

    bool VerifyVictory(const AEmpireGameState& Server)
    {
        const auto* Enemy = FindPiece(*Authority, EEmpirePieceKind::EnemyBase);
        bSawBaseDamage |= Enemy && Enemy->GetPiece().Health < Enemy->GetPiece().MaxHealth &&
            Enemy->GetPiece().Health > 0 && Server.Snapshot.Phase == EEmpireMatchPhase::InProgress;
        for (const auto& Seat : Seats)
        {
            const auto* Local = FindPiece(Seat.World(), EEmpirePieceKind::EnemyBase);
            if (Seat.State().Snapshot.Phase != EEmpireMatchPhase::Victory || !Local || Local->GetPiece().Health != 0)
            {
                return false;
            }
        }
        Test.TestTrue(TEXT("Partial base damage did not end the game; zero health produced victory on all five seats"),
            bSawBaseDamage && Enemy && Enemy->GetPiece().Health == 0 && Server.Snapshot.Phase == EEmpireMatchPhase::Victory);
        Test.AddInfo(FString::Printf(TEXT("M1 five-seat scripted victory at %ds. Not a five-human balance playtest."),
            Server.Snapshot.ElapsedSeconds));
        return Stop();
    }

    bool Next(EStep NewStep, const TCHAR* Name, double Timeout = 55.0)
    {
        Step = NewStep;
        StepName = Name;
        Deadline = FPlatformTime::Seconds() + Timeout;
        return false;
    }

    bool Fail(const TCHAR* Error)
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
    FSeat Seats[5]{
        {EEmpireFacility::Barracks, EEmpireUnitType::Swordsman, {-8, -1}, {-7, -6}, EEmpireResourceKind::Food},
        {EEmpireFacility::ArcheryRange, EEmpireUnitType::Archer, {-8, 1}, {-6, -6}, EEmpireResourceKind::Wood},
        {EEmpireFacility::Stable, EEmpireUnitType::Knight, {-6, -3}, {-5, -6}, EEmpireResourceKind::Gold},
        {EEmpireFacility::Workshop, EEmpireUnitType::Ram, {-6, 3}, {-5, 2}},
        {EEmpireFacility::Castle, EEmpireUnitType::Guard, {-11, -2}, {-10, -6}},
    };
    TWeakObjectPtr<UWorld> Authority;
    TSharedRef<TArray<EEmpireCommandResult>> Replies = MakeShared<TArray<EEmpireCommandResult>>();
    TSet<TWeakObjectPtr<AEmpireGrayboxPiece>> Defenders;
    TWeakObjectPtr<AEmpireGrayboxPiece> Raiders[3];
    EStep Step = EStep::Join;
    const TCHAR* StepName = TEXT("five connected owning controllers");
    double Deadline = FPlatformTime::Seconds() + 60.0;
    int32 SetbackSecond = 0;
    int32 LastRamHP = 0;
    int32 LastGuardHP = 0;
    int32 OutpostStartHP = 0;
    bool bReplacementOrdered = false;
    bool bRaidLaunched = false;
    bool bSawWorkerHit = false;
    bool bSawProtectedShot = false;
    bool bSawUnprotectedShot = false;
    bool bSawCavalryHit = false;
    bool bSawOutpostDamage = false;
    bool bSawBaseDamage = false;
};

bool RunFiveSeat(FAutomationTestBase& Test)
{
    if (!GEditor || GEditor->IsPlaySessionInProgress())
    {
        Test.AddError(TEXT("Run this test without an active Play In Editor session."));
        return false;
    }

    TStrongObjectPtr<ULevelEditorPlaySettings> Settings(NewObject<ULevelEditorPlaySettings>());
    Settings->SetPlayNetMode(EPlayNetMode::PIE_ListenServer);
    Settings->SetRunUnderOneProcess(true);
    Settings->SetPlayNumberOfClients(5);
    Settings->bLaunchSeparateServer = false;
    Settings->NetworkEmulationSettings.bIsNetworkEmulationEnabled = false;

    FRequestPlaySessionParams Request;
    Request.EditorPlaySettings = Settings.Get();
    Request.GlobalMapOverride = TEXT("/Engine/Maps/Entry");
    Request.bAllowOnlineSubsystem = false;
    GEditor->RequestPlaySession(Request);
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFiveSeatGraybox>(Test, MoveTemp(Settings)));
    return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEmpireGrayboxCoop, "EmpireDota.Editor.GrayboxCoop",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEmpireGrayboxCoop::RunTest(const FString&)
{
    return RunFiveSeat(*this);
}

#endif
