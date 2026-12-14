#include "Room/SEmpireRoomMenu.h"

#include "EmpireGameState.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "Graybox/EmpireBaseAlarm.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/EmpireMapCatalog.h"
#include "Graybox/GrayboxMap.h"
#include "Graybox/GrayboxRoundReport.h"
#include "IPAddress.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Room/EmpireRoomSubsystem.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
const FLinearColor Ink(0.90f, 0.94f, 0.96f);
const FLinearColor Subtle(0.60f, 0.71f, 0.77f);
const FLinearColor Gold(1.0f, 0.74f, 0.32f);
const FLinearColor Plate(0.024f, 0.054f, 0.073f);

FText Text(const TCHAR* Value)
{
    return FText::FromString(Value);
}

TSharedRef<STextBlock> Label(TAttribute<FText> Value, int32 Size = 12, FLinearColor Color = Ink)
{
    return SNew(STextBlock).Text(MoveTemp(Value)).ColorAndOpacity(Color).AutoWrapText(true)
        .Font(FCoreStyle::GetDefaultFontStyle(Size >= 20 ? TEXT("Bold") : TEXT("Regular"), Size));
}

TSharedRef<SButton> Action(TAttribute<FText> Caption, FSimpleDelegate Handler)
{
    // Fire on press as well as click so brief/sloppy pointer hits still start travel.
    return SNew(SButton).IsFocusable(false).ContentPadding(FMargin(12, 8))
        .OnPressed_Lambda([Handler]() { Handler.ExecuteIfBound(); })
        .OnClicked_Lambda([]() { return FReply::Handled(); })
        [Label(MoveTemp(Caption))];
}

TSharedRef<SVerticalBox> Page(TAttribute<FText> Title, TAttribute<FText> Subtitle)
{
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)
        [Label(MoveTemp(Title), 28)]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 15)
        [Label(MoveTemp(Subtitle), 12, Gold)];
}

template<typename Callback>
TAttribute<FText> DynamicText(Callback&& Read)
{
    return TAttribute<FText>::Create(TAttribute<FText>::FGetter::CreateLambda(Forward<Callback>(Read)));
}

TSharedRef<SWidget> BaseAlarmControl()
{
    return Action(DynamicText([]()
        { return Text(EmpireBaseAlarm::IsEnabled() ? TEXT("Base attack sound: on") : TEXT("Base attack sound: off")); }),
        FSimpleDelegate::CreateStatic(&EmpireBaseAlarm::Toggle));
}

UGameUserSettings* DisplaySettings()
{
    return GEngine ? GEngine->GetGameUserSettings() : nullptr;
}

void SetDisplay(EWindowMode::Type Mode, FIntPoint Size)
{
    if (auto* Settings = DisplaySettings())
    {
        Settings->SetFullscreenMode(Mode);
        Settings->SetScreenResolution(Mode == EWindowMode::WindowedFullscreen ? Settings->GetDesktopResolution() : Size);
        Settings->ApplySettings(false);
        Settings->ConfirmVideoMode();
        Settings->SaveSettings();
    }
}

int32 ListenPort(const UWorld& World)
{
    if (auto* Driver = World.GetNetDriver())
    {
        if (const auto Address = Driver->GetLocalAddr())
        {
            return Address->GetPort();
        }
    }
    return World.URL.Port;
}
}

void SEmpireRoomMenu::Construct(const FArguments&, UEmpireRoomSubsystem& Subsystem)
{
    Room = &Subsystem;
    SetVisibility(TAttribute<EVisibility>::CreateLambda([this]()
    {
        return GetPage() == EPage::Hidden ? EVisibility::Collapsed : EVisibility::Visible;
    }));

    ChildSlot
    [
        SNew(SOverlay)
        + SOverlay::Slot()
        [
            SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
                .BorderBackgroundColor(FLinearColor(0.008f, 0.017f, 0.024f, 0.80f)).Padding(0)
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(18)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            [
                SNew(SBox).WidthOverride(680)
                [
                    SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
                    .BorderBackgroundColor(Plate).Padding(FMargin(26, 22))
                    [
                        SNew(SWidgetSwitcher).WidgetIndex(this, &SEmpireRoomMenu::PageIndex)
                        + SWidgetSwitcher::Slot()[Page(Text(TEXT("Connecting")), Text(TEXT("Waiting for the room...")))]
                        + SWidgetSwitcher::Slot()[FrontPage()]
                        + SWidgetSwitcher::Slot()[JoinPage()]
                        + SWidgetSwitcher::Slot()[SettingsPage()]
                        + SWidgetSwitcher::Slot()[RoomPage()]
                        + SWidgetSwitcher::Slot()[MatchMenuPage()]
                        + SWidgetSwitcher::Slot()[ResultPage()]
                        + SWidgetSwitcher::Slot()[SNullWidget::NullWidget]
                    ]
                ]
            ]
        ]
    ];
}

int32 SEmpireRoomMenu::PageIndex() const
{
    return static_cast<int32>(GetPage());
}

SEmpireRoomMenu::EPage SEmpireRoomMenu::GetPage() const
{
    const auto* View = Snapshot();
    if (!Room.IsValid() || !Controller())
    {
        return EPage::Hidden;
    }
    if (!View || (!View->bFrontMenu && !LocalSeat()))
    {
        return EPage::Loading;
    }
    if (View->bFrontMenu)
    {
        return FrontSelection;
    }
    switch (View->Phase)
    {
    case EEmpireMatchPhase::Lobby: return EPage::Room;
    case EEmpireMatchPhase::InProgress: return Room->bMatchMenuOpen ? EPage::MatchMenu : EPage::Hidden;
    default: return EPage::Result;
    }
}

AEmpireGrayboxController* SEmpireRoomMenu::Controller() const
{
    return Room.IsValid() ? Room->PresentedController.Get() : nullptr;
}

const FEmpireMatchSnapshot* SEmpireRoomMenu::Snapshot() const
{
    const auto* Player = Controller();
    const auto* State = Player ? Player->GetWorld()->GetGameState<AEmpireGameState>() : nullptr;
    return State ? &State->Snapshot : nullptr;
}

const FEmpirePlayerView* SEmpireRoomMenu::LocalSeat() const
{
    const auto* View = Snapshot();
    const auto* Player = Controller();
    return View && Player ? View->Players.FindByPredicate([Id = Player->GetMatchPlayerId()](const auto& Seat)
        { return Seat.PlayerId == Id; }) : nullptr;
}

const FEmpirePlayerView* SEmpireRoomMenu::Occupant(EEmpireFacility Facility) const
{
    const auto* View = Snapshot();
    return View ? View->Players.FindByPredicate([Facility](const auto& Player) { return Player.Seat == Facility; }) : nullptr;
}

bool SEmpireRoomMenu::IsHost() const
{
    const auto* Player = Controller();
    return Player && Player->HasAuthority();
}

TSharedRef<SWidget> SEmpireRoomMenu::FrontPage()
{
    const auto Panel = Page(Text(TEXT("Empire Dota")), Text(TEXT("Cooperative RTS   /   Windows direct connect")));
    Panel->AddSlot().AutoHeight().Padding(0, 2)[Label(Text(TEXT("Map (built-in + Mods/Maps JSON)")), 13, Gold)];
    Panel->AddSlot().AutoHeight().Padding(0, 2)[Label(DynamicText([this]()
    {
        EmpireMapCatalog::Refresh();
        const FString Id = Room.IsValid() ? Room->GetSelectedMapId() : TEXT("stonepass");
        FEmpireMapDefinition Map = EmpireMapCatalog::Resolve(Id);
        return FText::FromString(FString::Printf(TEXT("Selected: %s%s%s"), *Map.DisplayName,
            Map.bFromMod ? TEXT("  [mod]") : TEXT(""),
            Map.Author.IsEmpty() ? TEXT("") : *FString::Printf(TEXT("  /  %s"), *Map.Author)));
    }), 12, Subtle)];
    {
        EmpireMapCatalog::Refresh();
        const auto Maps = EmpireMapCatalog::List();
        const int32 Columns = 2;
        auto Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(3));
        for (int32 Index = 0; Index < Maps.Num(); ++Index)
        {
            const FEmpireMapDefinition Map = Maps[Index];
            const FString Id = Map.Id;
            const FString LabelText = FString::Printf(TEXT("%s%s"), *Map.DisplayName,
                Map.bFromMod ? TEXT("  [mod]") : TEXT(""));
            Grid->AddSlot(Index % Columns, Index / Columns)
            [
                Action(FText::FromString(LabelText), FSimpleDelegate::CreateLambda([this, Id]()
                {
                    if (Room.IsValid())
                    {
                        Room->SetSelectedMapId(Id);
                    }
                }))
            ];
        }
        Panel->AddSlot().AutoHeight().Padding(0, 2, 0, 8)[Grid];
    }
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(Text(TEXT("Host LAN room   /   five players")), FSimpleDelegate::CreateLambda([this]()
        { if (Room.IsValid()) { Room->Host(false); } }))];
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(Text(TEXT("Join by address")), FSimpleDelegate::CreateLambda([this]() { FrontSelection = EPage::Join; }))];
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(Text(TEXT("Solo training   /   rapid scenario")), FSimpleDelegate::CreateLambda([this]()
        { if (Room.IsValid()) { Room->Host(true); } }))];
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(Text(TEXT("Display and sound settings")), FSimpleDelegate::CreateLambda([this]() { FrontSelection = EPage::Settings; }))];
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(Text(TEXT("Quit")), FSimpleDelegate::CreateLambda([this]()
        { if (auto* Player = Controller()) { UKismetSystemLibrary::QuitGame(Player, Player, EQuitPreference::Quit, false); } }))];
    Panel->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SavedSeatControls(false)];
    Panel->AddSlot().AutoHeight()[StatusLine()];
    return Panel;
}

TSharedRef<SWidget> SEmpireRoomMenu::JoinPage()
{
    const auto Panel = Page(Text(TEXT("Join a LAN room")),
        Text(TEXT("Use the host's LAN IPv4 or hostname and UDP port. The default port is 7777.")));
    Panel->AddSlot().AutoHeight().Padding(0, 2)[Label(Text(TEXT("Host address")), 12, Subtle)];
    Panel->AddSlot().AutoHeight().Padding(0, 0, 0, 7)
    [SAssignNew(HostInput, SEditableTextBox).Text(Text(TEXT("127.0.0.1")))
        .OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Method)
            { if (Method == ETextCommit::OnEnter) { SubmitAddress(); } })];
    Panel->AddSlot().AutoHeight().Padding(0, 2)[Label(Text(TEXT("UDP port")), 12, Subtle)];
    Panel->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
    [SAssignNew(PortInput, SEditableTextBox).Text(Text(TEXT("7777")))
        .OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Method)
            { if (Method == ETextCommit::OnEnter) { SubmitAddress(); } })];
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(Text(TEXT("Connect")), FSimpleDelegate::CreateSP(this, &SEmpireRoomMenu::SubmitAddress))];
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(DynamicText([this]() { return Text(Room.IsValid() && Room->JoinDeadline > 0.0 ? TEXT("Cancel") : TEXT("Back")); }),
        FSimpleDelegate::CreateLambda([this]()
        {
            if (Room.IsValid() && Room->JoinDeadline > 0.0) { Room->LeaveToFront(); }
            FrontSelection = EPage::Front;
        }))];
    Panel->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SavedSeatControls(true)];
    Panel->AddSlot().AutoHeight()[StatusLine()];
    return Panel;
}

void SEmpireRoomMenu::SubmitAddress()
{
    if (Room.IsValid() && HostInput && PortInput)
    {
        Room->Join(HostInput->GetText().ToString(), PortInput->GetText().ToString());
    }
}

TSharedRef<SWidget> SEmpireRoomMenu::SettingsPage()
{
    const auto Panel = Page(Text(TEXT("Display and sound settings")),
        Text(TEXT("Changes take effect immediately and are saved on this PC.")));
    Panel->AddSlot().AutoHeight().Padding(0, 2)[Label(DynamicText([]()
    {
        const auto* Settings = DisplaySettings();
        if (!Settings) { return FText::GetEmpty(); }
        const FIntPoint Resolution = Settings->GetScreenResolution();
        return FText::FromString(FString::Printf(TEXT("Current: %s  /  %d x %d"),
            Settings->GetFullscreenMode() == EWindowMode::WindowedFullscreen ? TEXT("Borderless") : TEXT("Windowed"),
            Resolution.X, Resolution.Y));
    }), 12, Subtle)];
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(Text(TEXT("Windowed   1280 x 720")), FSimpleDelegate::CreateLambda([]()
        { SetDisplay(EWindowMode::Windowed, {1280, 720}); }))];
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(Text(TEXT("Windowed   1600 x 900")), FSimpleDelegate::CreateLambda([]()
        { SetDisplay(EWindowMode::Windowed, {1600, 900}); }))];
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(Text(TEXT("Borderless desktop")), FSimpleDelegate::CreateLambda([]()
        { SetDisplay(EWindowMode::WindowedFullscreen, FIntPoint::ZeroValue); }))];
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(DynamicText([]()
        { const auto* Settings = DisplaySettings(); return Text(Settings && Settings->IsVSyncEnabled() ? TEXT("VSync: on") : TEXT("VSync: off")); }),
        FSimpleDelegate::CreateLambda([]()
        {
            if (auto* Settings = DisplaySettings())
            {
                Settings->SetVSyncEnabled(!Settings->IsVSyncEnabled());
                Settings->ApplyNonResolutionSettings();
                Settings->SaveSettings();
            }
        }))];
    Panel->AddSlot().AutoHeight().Padding(0, 2)[BaseAlarmControl()];
    Panel->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
    [Action(Text(TEXT("Back")), FSimpleDelegate::CreateLambda([this]() { FrontSelection = EPage::Front; }))];
    return Panel;
}

TSharedRef<SWidget> SEmpireRoomMenu::RoomPage()
{
    using enum EEmpireFacility;
    const auto Panel = Page(DynamicText([this]()
    {
        const auto* View = Snapshot();
        return FText::FromString(FString::Printf(TEXT("%s / Round %d"),
            View && View->RequiredPlayers == 1 ? TEXT("Stonepass Training") : TEXT("Stonepass LAN"), View ? View->RoundNumber : 1));
    }), DynamicText([this]()
    {
        const auto* View = Snapshot();
        const auto* Player = Controller();
        if (View && View->RequiredPlayers == 1)
        {
            return Text(TEXT("Choose a role and nation, then Ready / Enter. Barracks trains both infantry; nation sets unit looks."));
        }
        return IsHost() && View && View->RequiredPlayers > 1 && Player
            ? FText::FromString(FString::Printf(TEXT("Share this PC's LAN IPv4 or hostname and UDP port %d. Each player picks a role and nation."),
                ListenPort(*Player->GetWorld())))
            : Text(TEXT("Choose a military role and nation. Barracks trains both infantry; nation changes unit models."));
    }));
    Panel->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Label(DynamicText([this]()
    {
        int32 Connected = 0, Ready = 0;
        FString Roster;
        const auto* View = Snapshot();
        const auto* Me = LocalSeat();
        if (!View) { return FText::GetEmpty(); }
        for (const auto& Player : View->Players)
        {
            Connected += Player.bConnected ? 1 : 0;
            Ready += Player.bConnected && Player.bReady ? 1 : 0;
            Roster += FString::Printf(TEXT("   P%d %s%s%s"), Player.PlayerId,
                EmpireGraybox::NationName(Player.Nation),
                &Player == Me ? TEXT(" (you)") : TEXT(""), Player.bConnected ? TEXT("") : TEXT(" (reserved)"));
        }
        return FText::FromString(FString::Printf(TEXT("%d/%d connected   /   %d/%d ready\n%s"), Connected,
            View->RequiredPlayers, Ready, View->RequiredPlayers, *Roster.TrimStart()));
    }), 12, Subtle)];
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [
        SNew(SUniformGridPanel).SlotPadding(FMargin(3))
        + SUniformGridPanel::Slot(0, 0)[Role(TEXT("1   Barracks"), TEXT("Infantry / Swordsman + Spearman"), Barracks)]
        + SUniformGridPanel::Slot(1, 0)[Role(TEXT("2   Archer"), TEXT("Archery range / ranged support"), ArcheryRange)]
        + SUniformGridPanel::Slot(0, 1)[Role(TEXT("3   Knight"), TEXT("Stable / mobile cavalry"), Stable)]
        + SUniformGridPanel::Slot(1, 1)[Role(TEXT("4   Ram"), TEXT("Workshop / siege"), Workshop)]
        + SUniformGridPanel::Slot(0, 2)[Role(TEXT("5   Guard"), TEXT("Castle / escorts allies"), Castle)]
    ];
    Panel->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[Label(Text(TEXT("Nation (unit look)")), 13, Gold)];
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [
        SNew(SUniformGridPanel).SlotPadding(FMargin(3))
        + SUniformGridPanel::Slot(0, 0)[Nation(TEXT("France"), TEXT("Blue / gold royal infantry"), EEmpireNation::France)]
        + SUniformGridPanel::Slot(1, 0)[Nation(TEXT("Britain"), TEXT("Red / white infantry"), EEmpireNation::Britain)]
        + SUniformGridPanel::Slot(0, 1)[Nation(TEXT("China"), TEXT("Crimson / gold infantry"), EEmpireNation::China)]
        + SUniformGridPanel::Slot(1, 1)[Nation(TEXT("Holy Roman"), TEXT("Black / gold infantry"), EEmpireNation::HolyRoman)]
        + SUniformGridPanel::Slot(0, 2)[Nation(TEXT("Saracens"), TEXT("Teal / gold infantry"), EEmpireNation::Saracen)]
    ];
    auto ReadyButton = Action(DynamicText([this]()
        { const auto* Me = LocalSeat(); return Text(Me && Me->bReady ? TEXT("Not ready   [Enter]") : TEXT("Ready   [Enter]")); }),
        FSimpleDelegate::CreateLambda([this]()
        {
            if (auto* Player = Controller(); Player && LocalSeat())
            {
                FEmpireCommand Command;
                Command.Kind = EEmpireCommandKind::SetReady;
                Command.bReady = !LocalSeat()->bReady;
                Player->ServerSubmitCommand(Command);
            }
        }));
    ReadyButton->SetEnabled(TAttribute<bool>::CreateLambda([this]()
        { const auto* Me = LocalSeat(); return Me && Me->Seat != EEmpireFacility::None; }));
    Panel->AddSlot().AutoHeight().Padding(0, 4)[ReadyButton];
    auto ReleaseButton = Action(Text(TEXT("Free disconnected reservations")), FSimpleDelegate::CreateLambda([this]()
        { if (auto* Host = Controller()) { Host->ServerReleaseRoomReservations(); } }));
    ReleaseButton->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]()
    {
        const auto* View = Snapshot();
        return IsHost() && View && View->Players.ContainsByPredicate([](const auto& Seat) { return !Seat.bConnected; })
            ? EVisibility::Visible : EVisibility::Collapsed;
    }));
    Panel->AddSlot().AutoHeight().Padding(0, 2)[ReleaseButton];
    Panel->AddSlot().AutoHeight().Padding(0, 2)[LeaveButton()];
    Panel->AddSlot().AutoHeight().Padding(0, 5, 0, 0)[Label(DynamicText([this]()
    {
        const auto* Player = Controller();
        return Player ? FText::FromString(Player->GetRoomFeedback()) : FText::GetEmpty();
    }), 12, Gold)];
    return Panel;
}

TSharedRef<SWidget> SEmpireRoomMenu::Role(const TCHAR* Name, const TCHAR* Description,
    EEmpireFacility Seat)
{
    auto Button = Action(DynamicText([this, Name, Description, Seat]()
    {
        const auto* Owner = Occupant(Seat);
        FString Detail(Description);
        if (Owner && Owner == LocalSeat())
        {
            Detail = FString::Printf(TEXT("P%d   /   %s"), Owner->PlayerId,
                !Owner->bConnected ? TEXT("reserved") : Owner->bReady ? TEXT("ready") : TEXT("selected"));
        }
        else if (Owner)
        {
            Detail = TEXT("Seat taken");
        }
        return FText::FromString(FString::Printf(TEXT("%s\n%s"), Name, *Detail));
    }), FSimpleDelegate::CreateLambda([this, Seat]()
    {
        if (auto* Player = Controller())
        {
            FEmpireCommand Command;
            Command.Kind = EEmpireCommandKind::ChooseLoadout;
            Command.Seat = Seat;
            Player->ServerSubmitCommand(Command);
        }
    }));
    Button->SetEnabled(TAttribute<bool>::CreateLambda([this, Seat]()
    {
        const auto* Owner = Occupant(Seat);
        const auto* Me = LocalSeat();
        return Me && (!Owner || Owner == Me);
    }));
    return Button;
}

TSharedRef<SWidget> SEmpireRoomMenu::Nation(const TCHAR* Name, const TCHAR* Description, EEmpireNation Choice)
{
    auto Button = Action(DynamicText([this, Name, Description, Choice]()
    {
        const auto* Me = LocalSeat();
        const bool bMine = Me && Me->Nation == Choice;
        return FText::FromString(FString::Printf(TEXT("%s%s\n%s"), Name, bMine ? TEXT("   [selected]") : TEXT(""),
            Description));
    }), FSimpleDelegate::CreateLambda([this, Choice]()
    {
        if (auto* Player = Controller())
        {
            FEmpireCommand Command;
            Command.Kind = EEmpireCommandKind::ChooseNation;
            Command.Nation = Choice;
            Player->ServerSubmitCommand(Command);
        }
    }));
    Button->SetEnabled(TAttribute<bool>::CreateLambda([this]()
    {
        return LocalSeat() != nullptr;
    }));
    return Button;
}

TSharedRef<SWidget> SEmpireRoomMenu::MatchMenuPage()
{
    const auto Panel = Page(Text(TEXT("Match menu")), Text(TEXT("The battle continues while this menu is open.")));
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(Text(TEXT("Resume   [Esc]")), FSimpleDelegate::CreateLambda([this]()
        { if (Room.IsValid()) { Room->ToggleMatchMenu(); } }))];
    Panel->AddSlot().AutoHeight().Padding(0, 2)[BaseAlarmControl()];
    Panel->AddSlot().AutoHeight().Padding(0, 2)[LeaveButton()];
    return Panel;
}

TSharedRef<SWidget> SEmpireRoomMenu::ResultPage()
{
    const auto Panel = Page(DynamicText([this]()
    {
        const auto* View = Snapshot();
        return Text(View && View->Phase == EEmpireMatchPhase::Victory ? TEXT("Victory") : TEXT("Defeat"));
    }), DynamicText([this]()
    {
        const auto* View = Snapshot();
        if (!View) { return FText::GetEmpty(); }
        return FText::FromString(FString::Printf(TEXT("Round %d   /   %02d:%02d   /   %s"), View->RoundNumber,
            View->ElapsedSeconds / 60, View->ElapsedSeconds % 60,
            View->Phase == EEmpireMatchPhase::Victory ? TEXT("Enemy Main Base destroyed.") : TEXT("Your Main Base fell.")));
    }));
    Panel->AddSlot().AutoHeight().Padding(0, 0, 0, 11)[Label(DynamicText([this]()
    {
        const auto* Player = Controller();
        const auto* State = Player ? Player->GetWorld()->GetGameState<AEmpireGameState>() : nullptr;
        return State ? FText::FromString(FString::Join(EmpireGraybox::RoundReportLines(*State), TEXT("\n"))) : FText::GetEmpty();
    }), 13)];
    Panel->AddSlot().AutoHeight().Padding(0, 0, 0, 7)[Label(DynamicText([this]()
    {
        return Text(IsHost() ? TEXT("Players who are still connected will keep their identities and choose roles again.")
            : TEXT("Waiting for the host to return the team to the room."));
    }), 12, Subtle)];
    auto ReturnButton = Action(Text(TEXT("Return everyone to room   [Enter]")), FSimpleDelegate::CreateLambda([this]()
    {
        if (auto* Host = Controller(); Host && Snapshot()) { Host->ServerReturnToRoom(Snapshot()->RoundNumber); }
    }));
    ReturnButton->SetVisibility(TAttribute<EVisibility>::CreateLambda([this]()
        { return IsHost() ? EVisibility::Visible : EVisibility::Collapsed; }));
    Panel->AddSlot().AutoHeight().Padding(0, 2)[ReturnButton];
    Panel->AddSlot().AutoHeight().Padding(0, 2)[LeaveButton()];
    return Panel;
}

TSharedRef<SWidget> SEmpireRoomMenu::LeaveButton()
{
    return Action(DynamicText([this]()
        { return Text(IsHost() ? TEXT("Close room and return to menu") : TEXT("Leave room and return to menu")); }),
        FSimpleDelegate::CreateLambda([this]() { if (Room.IsValid()) { Room->LeaveToFront(); } }));
}

TSharedRef<SWidget> SEmpireRoomMenu::SavedSeatControls(bool bIncludeForget)
{
    // Front keeps only Reconnect: pairing Forget underneath made low Y-biased clicks
    // clear LastSeat before travel. Forget stays on the Join page.
    auto Panel = SNew(SVerticalBox)
        .Visibility_Lambda([this]()
        {
            return Room.IsValid() && !Room->LastSeat.TravelAddress.IsEmpty()
                ? EVisibility::Visible : EVisibility::Collapsed;
        });
    Panel->AddSlot().AutoHeight().Padding(0, 2)
    [Action(Text(TEXT("Reconnect to last room")), FSimpleDelegate::CreateLambda([this]()
        { if (Room.IsValid()) { Room->Reconnect(); } }))];
    if (bIncludeForget)
    {
        Panel->AddSlot().AutoHeight().Padding(0, 10, 0, 2)
        [Action(Text(TEXT("Forget saved seat")), FSimpleDelegate::CreateLambda([this]()
            { if (Room.IsValid()) { Room->ForgetSeat(); } }))];
    }
    return Panel;
}

TSharedRef<SWidget> SEmpireRoomMenu::StatusLine()
{
    // The timeout copy already says "Reconnect"; treat the line as a second hit target.
    return SNew(SButton).IsFocusable(false).ButtonStyle(FCoreStyle::Get(), TEXT("NoBorder"))
        .ContentPadding(FMargin(0, 2))
        .OnPressed_Lambda([this]()
        {
            if (Room.IsValid() && !Room->LastSeat.TravelAddress.IsEmpty())
            {
                Room->Reconnect();
            }
        })
        .OnClicked_Lambda([]() { return FReply::Handled(); })
        [Label(DynamicText([this]() { return Room.IsValid() ? FText::FromString(Room->Status) : FText::GetEmpty(); }), 12, Gold)];
}
