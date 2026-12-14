#pragma once

#include "EmpireMatchTypes.h"
#include "Widgets/SCompoundWidget.h"

class AEmpireGrayboxController;
class SEditableTextBox;
class UEmpireRoomSubsystem;

class SEmpireRoomMenu final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SEmpireRoomMenu) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& Arguments, UEmpireRoomSubsystem& Subsystem);

private:
    enum class EPage : uint8 { Loading, Front, Join, Settings, Room, MatchMenu, Result, Hidden };

    int32 PageIndex() const;
    EPage GetPage() const;
    AEmpireGrayboxController* Controller() const;
    const FEmpireMatchSnapshot* Snapshot() const;
    const FEmpirePlayerView* LocalSeat() const;
    const FEmpirePlayerView* Occupant(EEmpireFacility Facility) const;
    bool IsHost() const;
    TSharedRef<SWidget> FrontPage();
    TSharedRef<SWidget> JoinPage();
    TSharedRef<SWidget> SettingsPage();
    TSharedRef<SWidget> RoomPage();
    TSharedRef<SWidget> MatchMenuPage();
    TSharedRef<SWidget> ResultPage();
    TSharedRef<SWidget> Role(const TCHAR* Name, const TCHAR* Description, EEmpireFacility Seat);
    TSharedRef<SWidget> Nation(const TCHAR* Name, const TCHAR* Description, EEmpireNation Choice);
    TSharedRef<SWidget> LeaveButton();
    TSharedRef<SWidget> SavedSeatControls(bool bIncludeForget);
    TSharedRef<SWidget> StatusLine();
    void SubmitAddress();

    TWeakObjectPtr<UEmpireRoomSubsystem> Room;
    TSharedPtr<SEditableTextBox> HostInput;
    TSharedPtr<SEditableTextBox> PortInput;
    EPage FrontSelection = EPage::Front;
};
