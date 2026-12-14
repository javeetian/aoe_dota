#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Room/EmpireRoomTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "EmpireRoomSubsystem.generated.h"

class AEmpireGrayboxController;
class AEmpirePlayerController;
class SEmpireRoomMenu;
class SWidget;
class UGameViewportClient;
class UNetDriver;

// Travel, presentation, and the last guest seat live across local map/connection changes.
// The authority keeps the corresponding seat independently in the current room's game mode.
UCLASS()
class EMPIREDOTA_API UEmpireRoomSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    void Initialize(FSubsystemCollectionBase& Collection) override;
    void Deinitialize() override;

    bool WantsFrontMenu(const UWorld& World, const FString& Options) const;
    void AttachPresentation(AEmpireGrayboxController& Controller);
    bool HasPresentation(const AEmpireGrayboxController& Controller) const;
    bool IsMatchMenuOpen(const AEmpireGrayboxController& Controller) const;
    void ToggleMatchMenu();
    void DismissMatchMenu() { bMatchMenuOpen = false; }

    void HostTraining() { Host(true); }
    void HostLanRoom() { Host(false); }
    bool Join(const FString& Host, const FString& Port);
    bool Reconnect();
    void LeaveToFront();
    const FString& GetStatus() const { return Status; }
    const FString& GetSelectedMapId() const { return SelectedMapId; }
    void SetSelectedMapId(FString Id);

private:
    friend class AEmpirePlayerController;
    friend class SEmpireRoomMenu;

    void Host(bool bTraining);
    bool JoinEndpoint(const FString& Address);
    void ForgetSeat();
    FGuid CredentialFor(const AEmpirePlayerController& Player) const;
    void RememberSeat(const AEmpirePlayerController& Player, const FGuid& Credential);
    void ReceiveRoomNotice(EEmpireRoomNotice Notice);
    void NetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
    void TravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);
    void DetachPresentation();
    void RecoverToFront(FString Message);
    void OpenFront();
    bool TickTravel(float DeltaSeconds);

    struct FGuestSeat
    {
        FString NetworkEndpoint;
        FString TravelAddress;
        FGuid Credential;
    };

    FGuestSeat LastSeat;
    FString RequestedEndpoint;
    FString Status;
    FString SelectedMapId = TEXT("stonepass");
    double JoinDeadline = 0.0;
    bool bRecovering = false;
    bool bReturnRequested = false;
    bool bMatchMenuOpen = false;
    TWeakObjectPtr<AEmpireGrayboxController> PresentedController;
    TWeakObjectPtr<UGameViewportClient> PresentedViewport;
    TSharedPtr<SWidget> Presentation;
    FTSTicker::FDelegateHandle TravelTicker;
};
