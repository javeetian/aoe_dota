#include "Graybox/EmpireGrayboxHUD.h"

#include "EmpireGameState.h"
#include "Engine/Canvas.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/EmpireGrayboxGameMode.h"
#include "Graybox/EmpireGrayboxPiece.h"
#include "Graybox/GrayboxMap.h"
#include "Graybox/GrayboxResearchUI.h"
#include "Graybox/GrayboxRoundReport.h"
#include "Room/EmpireRoomSubsystem.h"

namespace
{
const FLinearColor HudPanel(0.018f, 0.035f, 0.052f, 0.94f);
const FLinearColor Muted(0.65f, 0.77f, 0.84f);
const FLinearColor Accent(1.0f, 0.79f, 0.36f);
const FLinearColor Good(0.37f, 0.94f, 0.81f);
const FLinearColor Danger(1.0f, 0.49f, 0.36f);

FString PieceName(const FEmpirePieceState& State)
{
    using namespace EmpireGraybox;
    switch (State.Kind)
    {
    case EEmpirePieceKind::FriendlyBase: return TEXT("Main Base");
    case EEmpirePieceKind::EnemyBase: return TEXT("Enemy Main Base");
    case EEmpirePieceKind::Outpost: return TEXT("Enemy Outpost");
    case EEmpirePieceKind::EnemyUnit: return EnemyName(State.EnemyRole);
    case EEmpirePieceKind::Plot: return TEXT("Building plot");
    case EEmpirePieceKind::Facility: return FacilityName(State.Facility);
    case EEmpirePieceKind::Resource: return ResourceName(State.Resource);
    case EEmpirePieceKind::FriendlyUnit:
        return State.Nation != EEmpireNation::None
            ? FString::Printf(TEXT("P%d %s %s"), State.PlayerId, NationName(State.Nation), UnitName(State.Unit))
            : FString::Printf(TEXT("P%d %s"), State.PlayerId, UnitName(State.Unit));
    default: return {};
    }
}

FString Stock(const FEmpireResources& Resources)
{
    return FString::Printf(TEXT("Food %d   Wood %d   Gold %d"), Resources.Food, Resources.Wood, Resources.Gold);
}
}

void AEmpireGrayboxHUD::DrawCentered(const FString& Text, float LineY, FLinearColor Color, float Scale)
{
    float Width, Height;
    GetTextSize(Text, Width, Height, nullptr, Scale);
    DrawText(Text, Color, (Canvas->ClipX - Width) * 0.5f, LineY, nullptr, Scale);
}

void AEmpireGrayboxHUD::DrawHUD()
{
    Super::DrawHUD();
    bTacticalPanelsDrawn = false;
    const auto* Player = Cast<AEmpireGrayboxController>(PlayerOwner);
    const auto* View = Player ? Player->GetSnapshot() : nullptr;
    if (!Canvas)
    {
        return;
    }
    if (!View)
    {
        DrawCentered(TEXT("Connecting to Empire Dota..."), Canvas->ClipY * 0.5f, FLinearColor::White);
        return;
    }
    if (View->bFrontMenu)
    {
        return;
    }

    const auto* Room = GetGameInstance()->GetSubsystem<UEmpireRoomSubsystem>();
    const bool bNativeMenu = Room && Room->HasPresentation(*Player);

    switch (View->Phase)
    {
    case EEmpireMatchPhase::Lobby:
        if (bNativeMenu)
        {
            return; // Slate draws the playable lobby, including command feedback.
        }
        DrawLobby(*Player, *View);
        break;
    case EEmpireMatchPhase::InProgress:
        DrawMatch(*Player, *View);
        break;
    default:
    {
        DrawMatch(*Player, *View);
        if (bNativeMenu)
        {
            break;
        }
        const bool bVictory = View->Phase == EEmpireMatchPhase::Victory;
        const auto* State = GetWorld()->GetGameState<AEmpireGameState>();
        const auto Report = State ? EmpireGraybox::RoundReportLines(*State) : TArray<FString>();
        const float Height = 132.0f + 20.0f * Report.Num();
        const float Top = (Canvas->ClipY - Height) * 0.5f;
        DrawRect(HudPanel, 0, Top, Canvas->ClipX, Height);
        DrawCentered(bVictory ? TEXT("VICTORY") : TEXT("DEFEAT"), Top + 12, bVictory ? Good : Danger, 2.2f);
        DrawCentered(FString::Printf(TEXT("Round %d  /  %02d:%02d  /  %s"), View->RoundNumber,
            View->ElapsedSeconds / 60, View->ElapsedSeconds % 60,
            bVictory ? TEXT("Enemy Main Base destroyed.") : TEXT("Your Main Base fell.")), Top + 66, FLinearColor::White);
        float LineY = Top + 91;
        for (const auto& Row : Report)
        {
            DrawCentered(Row, LineY, Good);
            LineY += 20;
        }
        DrawCentered(Player->HasAuthority() ? TEXT("Enter returns everyone to the room.")
            : TEXT("Waiting for the host to return the team to the room."), LineY + 9, Muted);
        break;
    }
    }
    if (!Player->Feedback.IsEmpty() && Player->FeedbackUntil > GetWorld()->GetRealTimeSeconds())
    {
        const float LineY = View->Phase == EEmpireMatchPhase::Lobby ? Canvas->ClipY * 0.5f + 150 : Canvas->ClipY - 112;
        DrawRect(HudPanel, 0, LineY - 5, Canvas->ClipX, 29);
        DrawCentered(Player->Feedback, LineY, Player->bFeedbackError ? Danger : Good, 1.1f);
    }
}

void AEmpireGrayboxHUD::DrawLobby(const AEmpireGrayboxController& Player, const FEmpireMatchSnapshot& View)
{
    using namespace EmpireGraybox;
    const float Width = FMath::Min(660.0f, Canvas->ClipX - 40.0f);
    const float Top = FMath::Max(10.0f, Canvas->ClipY * 0.5f - 145.0f);
    DrawRect(FLinearColor(0, 0, 0, 0.43f), 0, 0, Canvas->ClipX, Canvas->ClipY);
    DrawRect(HudPanel, (Canvas->ClipX - Width) * 0.5f, Top, Width, 284);
    DrawRect(Accent, (Canvas->ClipX - Width) * 0.5f, Top, Width, 3.0f);
    DrawCentered(TEXT("EMPIRE DOTA"), Top + 19, FLinearColor::White, 2.2f);
    DrawCentered(View.RequiredPlayers == 1 ? TEXT("STONEPASS / TRAINING") : TEXT("STONEPASS / CO-OP"), Top + 61, Accent, 1.05f);
    DrawCentered(TEXT("1 Barracks (Sword + Spear)    2 Archer    3 Knight    4 Ram    5 Guard"), Top + 92, Muted, 1.05f);
    DrawCentered(TEXT("Z France  X Britain  C China  V Holy Roman  N Saracens"), Top + 114, Muted, 1.05f);
    DrawCentered(TEXT("Choose role + nation, then Enter to ready."), Top + 140, FLinearColor::White, 1.1f);

    int32 ReadyCount = 0;
    FString Team;
    for (const auto& Seat : View.Players)
    {
        ReadyCount += Seat.bReady ? 1 : 0;
        Team += FString::Printf(TEXT("P%d: %s/%s%s  "), Seat.PlayerId,
            Seat.Seat == EEmpireFacility::None ? TEXT("-") : SeatRoleName(Seat.Seat),
            NationName(Seat.Nation), Seat.bReady ? TEXT("*") : TEXT(""));
    }
    DrawCentered(FString::Printf(TEXT("Players %d/%d  |  Ready %d/%d"), View.Players.Num(), View.RequiredPlayers,
        ReadyCount, View.RequiredPlayers), Top + 172, Accent, 1.15f);
    DrawCentered(Team, Top + 198, Muted);
    if (const auto* Me = Player.GetLocalPlayerView())
    {
        DrawCentered(FString::Printf(TEXT("You: P%d  /  %s  /  %s  /  %s"), Me->PlayerId,
            Me->Seat == EEmpireFacility::None ? TEXT("No role") : SeatRoleName(Me->Seat),
            NationName(Me->Nation),
            Me->bReady ? TEXT("Ready") : TEXT("Not ready")), Top + 228, Good, 1.05f);
    }
}

void AEmpireGrayboxHUD::DrawMatch(const AEmpireGrayboxController& Player, const FEmpireMatchSnapshot& View)
{
    using namespace EmpireGraybox;
    const auto* DirectUnit = Player.GetDirectViewUnit();
    if (!DirectUnit)
    {
        DrawPieces(Player);
    }
    DrawRect(HudPanel, 0, 0, Canvas->ClipX, 62);
    DrawText(FString::Printf(TEXT("Shared stockpile: %s"), *Stock(View.Available)),
        FLinearColor::White, 16, 9, nullptr, 1.28f);
    DrawText(FString::Printf(TEXT("Starter reserve: %s   |   Carry %d"), *Stock(View.StarterReserve),
        View.FarmerCarryCapacity), Muted, 16, 36);
    if (const auto* Me = Player.GetLocalPlayerView())
    {
        FString MapLabel = TEXT("Stonepass");
        if (const auto* Mode = Player.GetWorld()->GetAuthGameMode<AEmpireGrayboxGameMode>())
        {
            MapLabel = Mode->GetSelectedMapId();
        }
        const FString Status = FString::Printf(TEXT("P%d  %s  %s  |  %s  |  Slots %d/12  |  %02d:%02d"),
            Me->PlayerId, SeatRoleName(Me->Seat), NationName(Me->Nation), *MapLabel, Me->PopulationUsed,
            View.ElapsedSeconds / 60, View.ElapsedSeconds % 60);
        float Width, Height;
        GetTextSize(Status, Width, Height, nullptr, 1.15f);
        DrawText(Status, Good, Canvas->ClipX - Width - 16, 12, nullptr, 1.15f);
        DrawText(Me->FarmerRespawnSeconds > 0 ? FString::Printf(TEXT("Farmer returns in %ds"), Me->FarmerRespawnSeconds)
            : FString(TEXT("Objective: destroy the enemy Main Base to the east")), Accent, Canvas->ClipX * 0.5f, 36);
    }
    if (View.Phase == EEmpireMatchPhase::InProgress)
    {
        DrawTeamSignals(Player, View.ElapsedSeconds);
        if (!DirectUnit)
        {
            DrawTacticalPanels(Player, View);
        }
    }

    const float Bottom = Canvas->ClipY - 76;
    DrawRect(HudPanel, 0, Bottom, Canvas->ClipX, 76);
    if (DirectUnit)
    {
        const auto& State = DirectUnit->GetPiece();
        const float X = Canvas->ClipX * 0.5f;
        const float Y = Canvas->ClipY * 0.5f;
        DrawLine(X - 9, Y, X + 9, Y, HudPanel, 3.0f);
        DrawLine(X, Y - 9, X, Y + 9, HudPanel, 3.0f);
        DrawLine(X - 7, Y, X + 7, Y, FLinearColor::White, 1.0f);
        DrawLine(X, Y - 7, X, Y + 7, FLinearColor::White, 1.0f);
        DrawText(FString::Printf(TEXT("DIRECT VIEW  |  %s  |  HP %d/%d"), UnitName(State.Unit), State.Health, State.MaxHealth),
            Good, 16, Bottom + 7, nullptr, 1.16f);
        DrawText(State.Unit == EEmpireUnitType::Farmer ? TEXT("Aim and click a nearby resource or Main Base")
            : State.Unit == EEmpireUnitType::Guard ? TEXT("Aim and click to strike an enemy or escort a nearby ally")
            : TEXT("Aim and click to strike an enemy in range"), Accent, 16, Bottom + 30);
        DrawText(TEXT("WASD move   Mouse look   Wheel back / Esc return to command view"), Muted, 16, Bottom + 51);
        return;
    }
    if (Player.BuildChoice != EEmpireFacility::None)
    {
        DrawText(FString::Printf(TEXT("BUILD: %s  |  Click an empty plot  |  B or right-click cancels"),
            FacilityName(Player.BuildChoice)), Accent, 16, Bottom + 7, nullptr, 1.16f);
        DrawText(TEXT("1 Barracks   2 Archery Range   3 Stable   4 Workshop   5 Castle"), Muted, 16, Bottom + 30);
    }
    else
    {
        FString Detail = TEXT("No selection");
        FString ResearchDetail = ResearchPrompt;
        if (const auto* Selected = Player.Selection.Num() == 1 ? Player.Selection[0].Get() : nullptr)
        {
            const auto& State = Selected->GetPiece();
            Detail = PieceName(State);
            if (State.EscortTargetId > 0)
            {
                Detail += TEXT("   Escorting");
            }
            if (State.MaxHealth > 0)
            {
                Detail += FString::Printf(TEXT("   HP %d/%d"), State.Health, State.MaxHealth);
            }
            if (State.CarriedAmount > 0)
            {
                Detail += FString::Printf(TEXT("   Carrying %d %s"), State.CarriedAmount, ResourceName(State.CarriedResource));
            }
            if (State.Kind == EEmpirePieceKind::Resource)
            {
                Detail += FString::Printf(TEXT("   Remaining %d"), State.ResourceLeft);
            }
            if (const auto* Building = View.Buildings.FindByPredicate([Id = State.RuleId](const FEmpireBuildingView& Entry)
                { return Entry.BuildingId == Id; }))
            {
                for (const auto& Job : Building->TrainingJobs)
                {
                    if (Job.Seconds > 0)
                    {
                        Detail += FString::Printf(TEXT("   Training %s: %ds"), UnitName(Job.Troop), Job.Seconds);
                    }
                }
                if (Building->ResearchSeconds > 0)
                {
                    Detail += FString::Printf(TEXT("   %s: %ds"),
                        *ResearchName(Building->Research), Building->ResearchSeconds);
                }
                if (const auto* Local = Player.GetLocalPlayerView();
                    Local && Local->Seat == EEmpireFacility::Barracks && State.Kind == EEmpirePieceKind::Facility &&
                    State.Facility == EEmpireFacility::Barracks)
                {
                    Detail += TEXT("   T Swordsman / Y Spearman");
                }
                ResearchDetail = ResearchHint(State, *Building, Player.GetLocalPlayerView(), View);
            }
        }
        else if (Player.Selection.Num() > 1)
        {
            Detail = FString::Printf(TEXT("%d units selected"), Player.Selection.Num());
        }
        DrawText(Detail, Good, 16, Bottom + 6, nullptr, 1.16f);
        const FString Help = FString::Printf(TEXT("F farmer   G army   B build   T / Y train   |   %s"), *ResearchDetail);
        DrawText(Help, Muted, 16, Bottom + 29);
        const FString Groups = TEXT("Ctrl+1-9 save group   1-9 recall   double-tap focus");
        float HelpWidth, GroupWidth, Height;
        GetTextSize(Help, HelpWidth, Height);
        GetTextSize(Groups, GroupWidth, Height);
        if (HelpWidth + GroupWidth + 44 < Canvas->ClipX)
        {
            DrawText(Groups, Muted, Canvas->ClipX - GroupWidth - 16, Bottom + 29);
        }
    }
    const auto* Me = Player.GetLocalPlayerView();
    DrawText(Me && Me->Seat == EEmpireFacility::Castle
        ? TEXT("WASD pan   Wheel zoom / direct view   Right-click ally to escort   R rally   Space focus")
        : TEXT("WASD pan   Wheel zoom / direct view   Left select   Right order   R rally   Space focus"),
        Muted, 16, Bottom + 50);
    if (const auto* Room = GetGameInstance()->GetSubsystem<UEmpireRoomSubsystem>();
        Room && Room->HasPresentation(Player))
    {
        DrawText(TEXT("Esc: menu"), Muted, Canvas->ClipX - 92, Bottom + 7);
    }

    FVector2D End;
    if (Player.bDragging && Player.BuildChoice == EEmpireFacility::None && Player.GetMousePosition(End.X, End.Y))
    {
        const FVector2D Start = Player.DragStart;
        DrawLine(Start.X, Start.Y, End.X, Start.Y, Good, 1.0f);
        DrawLine(End.X, Start.Y, End.X, End.Y, Good, 1.0f);
        DrawLine(End.X, End.Y, Start.X, End.Y, Good, 1.0f);
        DrawLine(Start.X, End.Y, Start.X, Start.Y, Good, 1.0f);
    }
}

void AEmpireGrayboxHUD::DrawTeamSignals(const AEmpireGrayboxController& Player, int32 MatchSecond)
{
    const auto* State = GetWorld()->GetGameState<AEmpireGameState>();
    const auto* Priority = Player.GetPriorityTeamSignal();
    if (!State || !Priority)
    {
        return;
    }

    for (const auto& Signal : State->GetTeamSignals())
    {
        if (!Signal.IsActive(MatchSecond))
        {
            continue;
        }
        const bool bAlert = Signal.Kind == EEmpireTeamSignalKind::MainBaseUnderAttack;
        const bool bWarning = Signal.Kind == EEmpireTeamSignalKind::RaidApproaching;
        FVector2D Screen;
        if (!Player.ProjectWorldLocationToScreen(Signal.Location + FVector(0, 0, bAlert ? 210 : 45), Screen, true) ||
            Screen.X < 54 || Screen.X > Canvas->ClipX - 54 || Screen.Y < 104 || Screen.Y > Canvas->ClipY - 110)
        {
            continue;
        }
        const FLinearColor Color = bAlert ? Danger : bWarning ? Accent : Good;
        const float X = static_cast<float>(Screen.X);
        const float Y = static_cast<float>(Screen.Y);
        DrawLine(X, Y - 8, X + 8, Y, Color, 2.0f);
        DrawLine(X + 8, Y, X, Y + 8, Color, 2.0f);
        DrawLine(X, Y + 8, X - 8, Y, Color, 2.0f);
        DrawLine(X - 8, Y, X, Y - 8, Color, 2.0f);
        const FString Label = bAlert ? FString(TEXT("DEFEND")) : bWarning ? FString(TEXT("RAID APPROACH"))
            : FString::Printf(TEXT("P%d RALLY"), Signal.SenderId);
        float Width, Height;
        GetTextSize(Label, Width, Height);
        DrawRect(HudPanel, X - Width * 0.5f - 4, Y - 27, Width + 8, Height + 2);
        DrawText(Label, Color, X - Width * 0.5f, Y - 26);
    }

    const bool bDefend = Priority->Kind == EEmpireTeamSignalKind::MainBaseUnderAttack;
    const bool bWarning = Priority->Kind == EEmpireTeamSignalKind::RaidApproaching;
    const FString Banner = bDefend ? FString(TEXT("MAIN BASE UNDER ATTACK  |  SPACE TO FOCUS"))
        : bWarning ? FString::Printf(TEXT("FIRST RAID IN %ds  |  MAIN CROSSING  |  SPACE TO FOCUS"),
            Priority->ExpiresAtSecond - MatchSecond)
        : FString::Printf(TEXT("P%d RALLY  |  SPACE TO FOCUS"), Priority->SenderId);
    DrawRect(HudPanel, 0, 62, Canvas->ClipX, 26);
    DrawCentered(Banner, 66, bDefend ? Danger : bWarning ? Accent : Good, 1.05f);
}

void AEmpireGrayboxHUD::DrawPieces(const AEmpireGrayboxController& Player)
{
    const auto* View = Player.GetSnapshot();
    for (TActorIterator<AEmpireGrayboxPiece> It(GetWorld()); It; ++It)
    {
        const auto& State = It->GetPiece();
        const bool bSelected = Player.IsSelected(**It);
        const bool bOwn = Player.CanSelect(**It);
        const bool bPlot = State.Kind == EEmpirePieceKind::Plot;
        if (State.Kind == EEmpirePieceKind::None || (bPlot && !bSelected && Player.BuildChoice == EEmpireFacility::None))
        {
            continue;
        }
        FVector2D Screen;
        if (!Player.ProjectWorldLocationToScreen(It->GetLabelLocation(), Screen, true) ||
            Screen.X < 0 || Screen.X > Canvas->ClipX || Screen.Y < 56 || Screen.Y > Canvas->ClipY - 78)
        {
            continue;
        }
        const bool bEnemy = State.Kind == EEmpirePieceKind::EnemyBase || State.Kind == EEmpirePieceKind::EnemyUnit ||
            State.Kind == EEmpirePieceKind::Outpost;
        const FLinearColor Color = bSelected || bPlot ? Accent : bEnemy ? Danger : bOwn ? Good : FLinearColor::White;
        if (State.MaxHealth > 0)
        {
            const float Fraction = static_cast<float>(State.Health) / State.MaxHealth;
            DrawRect(HudPanel, Screen.X - 21, Screen.Y - 6, 42, 4);
            DrawRect(Color, Screen.X - 21, Screen.Y - 6, 42 * Fraction, 4);
        }
        if (State.Kind != EEmpirePieceKind::FriendlyUnit || bSelected || State.Unit == EEmpireUnitType::Farmer)
        {
            FString Label = PieceName(State);
            if (State.bConstructing && View)
            {
                if (const auto* Building = View->Buildings.FindByPredicate([Id = State.RuleId](const FEmpireBuildingView& B)
                    { return B.BuildingId == Id; }))
                {
                    Label += FString::Printf(TEXT(" (%ds)"), Building->ConstructionSeconds);
                }
            }
            else if (State.Kind == EEmpirePieceKind::Resource && State.ResourceLeft <= 0)
            {
                Label += TEXT(" (depleted)");
            }
            float Width, Height;
            GetTextSize(Label, Width, Height);
            DrawRect(HudPanel, Screen.X - Width * 0.5f - 4, Screen.Y, Width + 8, Height + 1);
            DrawText(Label, Color, Screen.X - Width * 0.5f, Screen.Y);
        }
    }
}
