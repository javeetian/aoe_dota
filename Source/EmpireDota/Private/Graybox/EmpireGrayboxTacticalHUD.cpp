#include "Graybox/EmpireGrayboxHUD.h"

#include "EmpireGameState.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "Graybox/EmpireGrayboxArena.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/EmpireGrayboxGameMode.h"
#include "Graybox/EmpireGrayboxPiece.h"
#include "Graybox/GrayboxMap.h"
#include "Rules/RulesCatalog.h"

namespace
{
constexpr double MapHalfX = (EmpireGraybox::HalfWidth + 0.5) * EmpireGraybox::CellSize;
constexpr double MapHalfY = (EmpireGraybox::HalfHeight + 0.5) * EmpireGraybox::CellSize;
const FLinearColor TacticsPanel(0.018f, 0.035f, 0.052f, 0.95f);
const FLinearColor TacticsMuted(0.65f, 0.77f, 0.84f);
const FLinearColor TacticsOwn(0.37f, 0.94f, 0.81f);
const FLinearColor TacticsAlly(0.37f, 0.62f, 0.96f);
const FLinearColor TacticsEnemy(1.0f, 0.49f, 0.36f);
const FLinearColor TacticsAmber(1.0f, 0.79f, 0.36f);
const FLinearColor MapSignalTint(0.87f, 0.65f, 1.0f);
const FLinearColor MapFoodTint(0.95f, 0.52f, 0.75f);
const FLinearColor MapWoodTint(0.50f, 0.76f, 0.32f);
const FLinearColor MapGoldTint(1.0f, 0.86f, 0.36f);

struct FSeatProduction
{
    int32 Ready = 0;
    int32 Building = 0;
    int32 Training = 0;
    int32 NextBuilding = MAX_int32;
    int32 NextTraining = MAX_int32;

    FString Describe() const
    {
        if (Training > 0)
        {
            const FString Builds = Building > 0 ? FString::Printf(TEXT(" +%d site"), Building) : FString();
            return FString::Printf(TEXT("%d train / %ds%s"), Training, NextTraining, *Builds);
        }
        if (Building > 0)
        {
            return FString::Printf(TEXT("Build %ds%s"), NextBuilding, Ready > 0 ? TEXT(" + ready") : TEXT(""));
        }
        return Ready > 0 ? FString::Printf(TEXT("%d ready"), Ready) : FString(TEXT("No facility"));
    }
};

FSeatProduction ReadSeatProduction(const FEmpireMatchSnapshot& View, EEmpireFacility Seat)
{
    FSeatProduction Status;
    for (const auto& Facility : View.Buildings)
    {
        if (Facility.Type != Seat)
        {
            continue;
        }
        if (Facility.ConstructionSeconds > 0)
        {
            ++Status.Building;
            Status.NextBuilding = FMath::Min(Status.NextBuilding, Facility.ConstructionSeconds);
        }
        else if (!Facility.TrainingJobs.IsEmpty())
        {
            Status.Training += Facility.TrainingJobs.Num();
            for (const auto& Job : Facility.TrainingJobs)
            {
                if (Job.Seconds > 0)
                {
                    Status.NextTraining = FMath::Min(Status.NextTraining, Job.Seconds);
                }
            }
        }
        else
        {
            ++Status.Ready;
        }
    }
    return Status;
}

FString DescribeWorker(const FEmpireMatchSnapshot& View, const FEmpirePlayerView& Seat, const FEmpirePieceState* Worker)
{
    if (Seat.FarmerId == 0)
    {
        return Seat.FarmerRespawnSeconds > 0 ? FString::Printf(TEXT("Respawn %ds"), Seat.FarmerRespawnSeconds)
            : FString(TEXT("Unavailable"));
    }
    for (const auto& Building : View.Buildings)
    {
        if (Building.BuilderId == Seat.FarmerId && Building.ConstructionSeconds > 0)
        {
            return FString::Printf(TEXT("Building %ds"), Building.ConstructionSeconds);
        }
    }
    if (!Worker)
    {
        return TEXT("Syncing");
    }
    const auto Action = Worker->FarmerAction;
    if (Action == EEmpireWorldAction::Construct)
    {
        return TEXT("To plot");
    }
    if (Worker->CarriedAmount > 0)
    {
        const TCHAR* Work = Action == EEmpireWorldAction::Gather || Action == EEmpireWorldAction::Deliver
            ? TEXT("Hauling") : Action == EEmpireWorldAction::Move ? TEXT("Moving") : TEXT("Holding");
        return FString::Printf(TEXT("%s %d %s"), Work, Worker->CarriedAmount, EmpireGraybox::ResourceName(Worker->CarriedResource));
    }
    switch (Action)
    {
    case EEmpireWorldAction::Gather: return TEXT("Gathering");
    case EEmpireWorldAction::Deliver: return TEXT("Returning");
    case EEmpireWorldAction::Move: return TEXT("Moving");
    default: return TEXT("Idle");
    }
}

struct FCoachPrompt
{
    FString Step;
    FString Instruction;
};

FCoachPrompt CoachPrompt(const FEmpirePlayerView& Me, const FEmpireSeatRoundStats* Stats,
    const FEmpirePieceState* Worker, const FSeatProduction& Production, int32 Army, bool bOutpostUp)
{
    if (Army > 0)
    {
        return {TEXT("4/4  Destroy the enemy Main Base"),
            bOutpostUp ? TEXT("Press G, focus OUTPOST or GOAL, then right-click the target.")
                : TEXT("G selects army. Focus GOAL on the map, then right-click the base.")};
    }
    const TCHAR* TrainStep = Stats && Stats->MilitaryProduced > 0 ? TEXT("3/4  Replace lost troops")
        : TEXT("3/4  Train your first troop");
    if (Production.Training > 0)
    {
        return {TrainStep, FString::Printf(TEXT("%s ready in %ds. G selects troops when they deploy."),
            EmpireGraybox::SeatRoleName(Me.Seat), Production.NextTraining)};
    }
    const bool bDelivered = Stats && (Stats->Delivered.Food > 0 || Stats->Delivered.Wood > 0 || Stats->Delivered.Gold > 0);
    if (!bDelivered && !Me.bStarterBuildingSpent && Production.Building == 0 && Production.Ready == 0)
    {
        const TCHAR* Instruction = Me.FarmerId == 0 ? TEXT("Wait for your farmer to return, then press F.")
            : Worker && Worker->FarmerAction == EEmpireWorldAction::Gather ? TEXT("Wait for the farmer to bring a load back to HOME.")
            : TEXT("Press F, then right-click a resource. The farmer delivers automatically.");
        return {TEXT("1/4  Collect and deliver resources"), Instruction};
    }
    if (Production.Ready == 0)
    {
        const FString Instruction = Production.Building > 0
            ? FString::Printf(TEXT("Your %s will be ready in %ds."), EmpireGraybox::FacilityName(Me.Seat), Production.NextBuilding)
            : Me.FarmerId == 0 ? FString(TEXT("Wait for your farmer to return, then press B."))
            : FString::Printf(TEXT("Press B, then click an empty plot near HOME for your %s."), EmpireGraybox::FacilityName(Me.Seat));
        return {TEXT("2/4  Construct your production building"), Instruction};
    }
    if (Me.Seat == EEmpireFacility::Barracks)
    {
        return {TrainStep, TEXT("Left-click your Barracks, then T for Swordsman or Y for Spearman.")};
    }
    const auto Troop = static_cast<EEmpireUnitType>(empire::rules::catalog::TrainableTroopAt(
        static_cast<empire::rules::Facility>(Me.Seat), 0));
    return {TrainStep,
        FString::Printf(TEXT("Left-click your %s, then press T to train a %s."), EmpireGraybox::FacilityName(Me.Seat),
            EmpireGraybox::UnitName(Troop))};
}
}

bool AEmpireGrayboxHUD::HitTestTactical(const FVector2D& Cursor, TOptional<FVector>& MapFocus) const
{
    MapFocus.Reset();
    if (!bTacticalPanelsDrawn)
    {
        return false;
    }
    if (MapBounds.IsInsideOrOn(Cursor))
    {
        const FVector2D Offset = Cursor - MapBounds.GetCenter();
        const FVector2D Size = MapBounds.GetSize();
        const FVector Edge = EmpireGraybox::ToWorld({EmpireGraybox::HalfWidth, EmpireGraybox::HalfHeight});
        MapFocus = FVector(FMath::Clamp(Offset.X * 2.0 * MapHalfX / Size.X, -Edge.X, Edge.X),
            FMath::Clamp(Offset.Y * 2.0 * MapHalfY / Size.Y, -Edge.Y, Edge.Y), 0);
        return true;
    }
    return MapPanelBounds.IsInsideOrOn(Cursor) || TeamBounds.IsInsideOrOn(Cursor) ||
        (CoachBounds.IsSet() && CoachBounds->IsInsideOrOn(Cursor));
}

void AEmpireGrayboxHUD::DrawTacticalPanels(const AEmpireGrayboxController& Player, const FEmpireMatchSnapshot& View)
{
    using namespace EmpireGraybox;
    const float Scale = FMath::Clamp(FMath::Min(Canvas->ClipX / 1024.0f, Canvas->ClipY / 620.0f), 0.50f, 1.0f);
    const float LowerEdge = Canvas->ClipY - 124;
    const FVector2D MapSize = FVector2D(2 * HalfWidth + 1, 2 * HalfHeight + 1) * (8.0 * Scale);
    const FVector2D MapPanelSize = MapSize + FVector2D(16, 55) * Scale;
    const FVector2D MapOrigin(Canvas->ClipX - 12 - MapPanelSize.X, LowerEdge - MapPanelSize.Y);
    const FVector2D MapStart = MapOrigin + FVector2D(8, 22) * Scale;
    MapPanelBounds = FBox2D(MapOrigin, MapOrigin + MapPanelSize);
    MapBounds = FBox2D(MapStart, MapStart + MapSize);
    CoachBounds.Reset();
    bTacticalPanelsDrawn = true;

    const auto Project = [&MapStart, &MapSize](const FVector& World)
    {
        return MapStart + FVector2D((World.X + MapHalfX) / (2 * MapHalfX) * MapSize.X,
            (World.Y + MapHalfY) / (2 * MapHalfY) * MapSize.Y);
    };
    const auto Dot = [this, Scale](const FVector2D& Position, float Size, const FLinearColor& Color)
    {
        const float Pixels = Size * Scale;
        DrawRect(Color, Position.X - Pixels * 0.5f, Position.Y - Pixels * 0.5f, Pixels, Pixels);
    };
    DrawRect(TacticsPanel, MapOrigin.X, MapOrigin.Y, MapPanelSize.X, MapPanelSize.Y);
    DrawText(TEXT("BATTLEFIELD  /  click to focus"), FLinearColor::White, MapStart.X, MapOrigin.Y + 4 * Scale, nullptr, Scale);
    DrawRect(FLinearColor(0.11f, 0.17f, 0.14f), MapStart.X, MapStart.Y, MapSize.X, MapSize.Y);
    {
        const AEmpireGrayboxArena* Arena = nullptr;
        for (TActorIterator<AEmpireGrayboxArena> It(Player.GetWorld()); It; ++It)
        {
            Arena = *It;
            break;
        }
        if (Arena)
        {
            for (const FIntPoint Cell : Arena->GetLayout().RidgeCells)
            {
                Dot(Project(ToWorld(Cell)), 8, FLinearColor(0.35f, 0.41f, 0.47f));
            }
        }
        else
        {
            for (int32 Y = -HalfHeight; Y <= HalfHeight; ++Y)
            {
                const FIntPoint Cell(0, Y);
                if (IsRidge(Cell))
                {
                    Dot(Project(ToWorld(Cell)), 8, FLinearColor(0.35f, 0.41f, 0.47f));
                }
            }
        }
    }

    TArray<const FEmpirePieceState*, TInlineAllocator<5>> Workers;
    TArray<TPair<FVector2D, const TCHAR*>, TInlineAllocator<3>> Landmarks;
    bool bOutpostUp = false;
    const int32 LocalId = Player.GetMatchPlayerId();
    for (TActorIterator<AEmpireGrayboxPiece> It(GetWorld()); It; ++It)
    {
        const auto& Piece = It->GetPiece();
        const FVector2D Spot = Project(It->GetActorLocation());
        if (!MapBounds.IsInsideOrOn(Spot) || (Piece.MaxHealth > 0 && Piece.Health <= 0))
        {
            continue;
        }
        switch (Piece.Kind)
        {
        case EEmpirePieceKind::FriendlyBase: Dot(Spot, 10, TacticsAlly); Landmarks.Emplace(Spot, TEXT("HOME")); break;
        case EEmpirePieceKind::EnemyBase: Dot(Spot, 10, TacticsEnemy); Landmarks.Emplace(Spot, TEXT("GOAL")); break;
        case EEmpirePieceKind::Outpost:
            Dot(Spot, 7, TacticsEnemy);
            Landmarks.Emplace(Spot, TEXT("OUTPOST"));
            bOutpostUp = true;
            break;
        case EEmpirePieceKind::Plot: Dot(Spot, 3, FLinearColor(0.29f, 0.38f, 0.36f)); break;
        case EEmpirePieceKind::Facility: Dot(Spot, 6, Piece.bConstructing ? TacticsAmber : TacticsAlly); break;
        case EEmpirePieceKind::Resource:
            Dot(Spot, 5, Piece.ResourceLeft <= 0 ? TacticsMuted * 0.42f :
                Piece.Resource == EEmpireResourceKind::Wood ? MapWoodTint :
                Piece.Resource == EEmpireResourceKind::Gold ? MapGoldTint : MapFoodTint);
            break;
        case EEmpirePieceKind::EnemyUnit: Dot(Spot, 4, TacticsEnemy); break;
        case EEmpirePieceKind::FriendlyUnit:
            if (Piece.Unit == EEmpireUnitType::Farmer)
            {
                Workers.Add(&Piece);
            }
            Dot(Spot, Piece.PlayerId == LocalId ? 5 : 3, Piece.PlayerId == LocalId ? TacticsOwn : TacticsAlly);
            break;
        default: break;
        }
    }
    for (const auto& Mark : Landmarks)
    {
        float Width, Height;
        GetTextSize(Mark.Value, Width, Height, nullptr, 0.8f * Scale);
        DrawRect(TacticsPanel, Mark.Key.X - Width * 0.5f - 2, Mark.Key.Y + 6 * Scale, Width + 4, Height);
        DrawText(Mark.Value, FLinearColor::White, Mark.Key.X - Width * 0.5f, Mark.Key.Y + 6 * Scale, nullptr, 0.8f * Scale);
    }
    const auto* State = GetWorld()->GetGameState<AEmpireGameState>();
    if (State)
    {
        for (const auto& Signal : State->GetTeamSignals())
        {
            if (!Signal.IsActive(View.ElapsedSeconds))
            {
                continue;
            }
            const auto SignalColor = Signal.Kind == EEmpireTeamSignalKind::Rally ? MapSignalTint :
                Signal.Kind == EEmpireTeamSignalKind::RaidApproaching ? TacticsAmber : TacticsEnemy;
            const FVector2D Spot = Project(Signal.Location);
            const float X = Spot.X, Y = Spot.Y, R = 7 * Scale;
            DrawLine(X, Y - R, X + R, Y, SignalColor, 1.5f);
            DrawLine(X + R, Y, X, Y + R, SignalColor, 1.5f);
            DrawLine(X, Y + R, X - R, Y, SignalColor, 1.5f);
            DrawLine(X - R, Y, X, Y - R, SignalColor, 1.5f);
        }
    }
    const FVector2D Camera = Project(Player.Focus);
    const float CameraX = Camera.X, CameraY = Camera.Y, Arm = 5 * Scale;
    DrawLine(CameraX - Arm, CameraY, CameraX + Arm, CameraY, FLinearColor::White, 1.0f);
    DrawLine(CameraX, CameraY - Arm, CameraX, CameraY + Arm, FLinearColor::White, 1.0f);

    const auto Legend = [this, &Dot, &MapStart, &MapSize, Scale](float X, float Y, const TCHAR* Text, const FLinearColor& Color)
    {
        const FVector2D Point(MapStart.X + X * Scale, MapStart.Y + MapSize.Y + Y * Scale);
        Dot(Point + FVector2D(2, 6) * Scale, 4, Color);
        DrawText(Text, Color, Point.X + 8 * Scale, Point.Y, nullptr, 0.82f * Scale);
    };
    Legend(0, 3, TEXT("You"), TacticsOwn);
    Legend(46, 3, TEXT("Allies"), TacticsAlly);
    Legend(103, 3, TEXT("Enemy"), TacticsEnemy);
    Legend(163, 3, TEXT("Rally"), MapSignalTint);
    Legend(0, 17, TEXT("Food"), MapFoodTint);
    Legend(46, 17, TEXT("Wood"), MapWoodTint);
    Legend(103, 17, TEXT("Gold"), MapGoldTint);
    Legend(163, 17, TEXT("Raid"), TacticsAmber);

    const FVector2D TeamOrigin(12, 96);
    const FVector2D TeamSize = FVector2D(420, 42 + 19 * View.Players.Num()) * Scale;
    TeamBounds = FBox2D(TeamOrigin, TeamOrigin + TeamSize);
    DrawRect(TacticsPanel, TeamOrigin.X, TeamOrigin.Y, TeamSize.X, TeamSize.Y);
    const auto TextAt = [this, Scale](const FVector2D& Origin, const FString& Text, float X, float Y,
        float MaxWidth, const FLinearColor& Color, float FontScale = 1.0f)
    {
        float Width, Height;
        GetTextSize(Text, Width, Height, nullptr, FontScale);
        const float Fit = Width > MaxWidth ? FontScale * MaxWidth / Width : FontScale;
        DrawText(Text, Color, Origin.X + X * Scale, Origin.Y + Y * Scale, nullptr, Fit * Scale);
    };
    int32 Connected = 0;
    for (const auto& Seat : View.Players)
    {
        Connected += Seat.bConnected ? 1 : 0;
    }
    TextAt(TeamOrigin, FString::Printf(TEXT("TEAM  /  %d of %d connected"), Connected, View.RequiredPlayers),
        9, 4, 400, FLinearColor::White);
    TextAt(TeamOrigin, TEXT("SEAT"), 9, 23, 120, TacticsMuted, 0.82f);
    TextAt(TeamOrigin, TEXT("ARMY"), 140, 23, 43, TacticsMuted, 0.82f);
    TextAt(TeamOrigin, TEXT("FARMER"), 188, 23, 101, TacticsMuted, 0.82f);
    TextAt(TeamOrigin, TEXT("PRODUCTION"), 293, 23, 119, TacticsMuted, 0.82f);
    const auto* Stats = State ? State->GetRoundStats() : nullptr;
    float RowY = 37;
    for (const auto& Seat : View.Players)
    {
        int32 Army = 0;
        for (const auto& Unit : View.Units)
        {
            Army += Unit.OwnerId == Seat.PlayerId && Unit.Type != EEmpireUnitType::Farmer ? 1 : 0;
        }
        const auto* FoundWorker = Workers.FindByPredicate([Id = Seat.FarmerId](const FEmpirePieceState* Entry)
            { return Entry->RuleId == Id; });
        const auto* Worker = FoundWorker ? *FoundWorker : nullptr;
        const auto Production = ReadSeatProduction(View, Seat.Seat);
        const bool bMe = Seat.PlayerId == LocalId;
        const FLinearColor Color = !Seat.bConnected ? TacticsMuted : bMe ? TacticsOwn : FLinearColor::White;
        TextAt(TeamOrigin, FString::Printf(TEXT("P%d %s/%s%s"), Seat.PlayerId, SeatRoleName(Seat.Seat),
            NationName(Seat.Nation),
            bMe ? TEXT(" (you)") : !Seat.bConnected ? TEXT(" (offline)") : TEXT("")), 9, RowY, 124, Color);
        TextAt(TeamOrigin, FString::FromInt(Army), 140, RowY, 43, Color);
        TextAt(TeamOrigin, DescribeWorker(View, Seat, Worker), 188, RowY, 101, Color);
        TextAt(TeamOrigin, Production.Describe(), 293, RowY, 119, Color);
        RowY += 19;

        if (bMe && View.RequiredPlayers == 1)
        {
            const auto Prompt = CoachPrompt(Seat, Stats ? Stats->FindSeat(LocalId) : nullptr, Worker, Production, Army, bOutpostUp);
            const FVector2D CoachOrigin(12, LowerEdge - 51 * Scale);
            const FVector2D CoachSize = FVector2D(420, 51) * Scale;
            CoachBounds.Emplace(CoachOrigin, CoachOrigin + CoachSize);
            DrawRect(TacticsPanel, CoachOrigin.X, CoachOrigin.Y, CoachSize.X, CoachSize.Y);
            TextAt(CoachOrigin, Prompt.Step, 9, 5, 402, TacticsAmber);
            TextAt(CoachOrigin, Prompt.Instruction, 9, 25, 402, FLinearColor::White);
        }
    }
}
