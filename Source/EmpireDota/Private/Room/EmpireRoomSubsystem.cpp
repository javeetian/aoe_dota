#include "Room/EmpireRoomSubsystem.h"

#include "EmpireGameMode.h"
#include "EmpireGameState.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Graybox/EmpireGrayboxController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Room/SEmpireRoomMenu.h"

namespace
{
bool IsAsciiDigit(TCHAR C)
{
    return C >= TEXT('0') && C <= TEXT('9');
}

bool IsAsciiLetter(TCHAR C)
{
    return (C >= TEXT('a') && C <= TEXT('z')) || (C >= TEXT('A') && C <= TEXT('Z'));
}

bool IsDirectHost(const FString& Host)
{
    if (Host.IsEmpty() || Host.Len() > 253)
    {
        return false;
    }

    TArray<FString> Labels;
    Host.ParseIntoArray(Labels, TEXT("."), false);
    if (!Labels.IsEmpty() && Labels.Last().IsEmpty() && Host.EndsWith(TEXT(".")))
    {
        Labels.Pop(); // DNS's optional final root label.
    }
    if (Labels.IsEmpty())
    {
        return false;
    }
    bool bNumeric = true;
    for (const FString& Label : Labels)
    {
        if (Label.IsEmpty() || Label.Len() > 63 || Label[0] == TEXT('-') || Label[Label.Len() - 1] == TEXT('-'))
        {
            return false;
        }
        for (const TCHAR C : Label)
        {
            if (!IsAsciiDigit(C))
            {
                if (!IsAsciiLetter(C) && C != TEXT('-'))
                {
                    return false;
                }
                bNumeric = false;
            }
        }
    }
    if (bNumeric)
    {
        if (Labels.Num() != 4 || Host.EndsWith(TEXT(".")))
        {
            return false;
        }
        for (const FString& Octet : Labels)
        {
            if (Octet.Len() > 3 || FCString::Atoi(*Octet) > 255)
            {
                return false;
            }
        }
    }
    return true;
}

FString ConnectedEndpoint(const AEmpirePlayerController& Player)
{
    const auto* Driver = Player.GetWorld()->GetNetDriver();
    return Driver && Driver->ServerConnection
        ? Driver->ServerConnection->LowLevelGetRemoteAddress(true) : FString();
}

bool ExplicitPlayMap()
{
    const TCHAR* Args = FCommandLine::Get();
    FString Token;
    while (FParse::Token(Args, Token, false))
    {
        if (Token.StartsWith(TEXT("/Engine/Maps/")) || Token.StartsWith(TEXT("/Game/")))
        {
            return true;
        }
    }
    return false;
}
}

void UEmpireRoomSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (GEngine)
    {
        GEngine->OnNetworkFailure().AddUObject(this, &UEmpireRoomSubsystem::NetworkFailure);
        GEngine->OnTravelFailure().AddUObject(this, &UEmpireRoomSubsystem::TravelFailure);
    }
    TravelTicker = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateUObject(this, &UEmpireRoomSubsystem::TickTravel), 0.1f);
}

void UEmpireRoomSubsystem::Deinitialize()
{
    FTSTicker::RemoveTicker(TravelTicker);
    if (GEngine)
    {
        GEngine->OnNetworkFailure().RemoveAll(this);
        GEngine->OnTravelFailure().RemoveAll(this);
    }
    DetachPresentation();
    ForgetSeat();
    Super::Deinitialize();
}

bool UEmpireRoomSubsystem::WantsFrontMenu(const UWorld& World, const FString& Options) const
{
    if (UGameplayStatics::HasOption(Options, EmpireRoom::FrontOption) || bRecovering)
    {
        return true;
    }
    return World.WorldType == EWorldType::Game && !IsRunningDedicatedServer() &&
        !UGameplayStatics::HasOption(Options, TEXT("EmpirePlayers")) &&
        !UGameplayStatics::HasOption(Options, TEXT("EmpireScenario")) && !ExplicitPlayMap();
}

void UEmpireRoomSubsystem::AttachPresentation(AEmpireGrayboxController& Controller)
{
    if (Controller.GetWorld()->WorldType != EWorldType::Game || !FSlateApplication::IsInitialized())
    {
        return;
    }
    if (auto* Viewport = GetGameInstance()->GetGameViewportClient())
    {
        DetachPresentation();
        PresentedController = &Controller;
        PresentedViewport = Viewport;
        Presentation = SNew(SEmpireRoomMenu, *this);
        Viewport->AddViewportWidgetContent(Presentation.ToSharedRef(), 40);
    }
}

void UEmpireRoomSubsystem::DetachPresentation()
{
    if (auto* Viewport = PresentedViewport.Get(); Viewport && Presentation.IsValid())
    {
        Viewport->RemoveViewportWidgetContent(Presentation.ToSharedRef());
    }
    PresentedController.Reset();
    PresentedViewport.Reset();
    Presentation.Reset();
    bMatchMenuOpen = false;
}

bool UEmpireRoomSubsystem::HasPresentation(const AEmpireGrayboxController& Controller) const
{
    return Presentation.IsValid() && PresentedController.Get() == &Controller;
}

bool UEmpireRoomSubsystem::IsMatchMenuOpen(const AEmpireGrayboxController& Controller) const
{
    return bMatchMenuOpen && HasPresentation(Controller);
}

void UEmpireRoomSubsystem::ToggleMatchMenu()
{
    if (const auto* World = GetGameInstance()->GetWorld())
    {
        if (const auto* State = World->GetGameState<AEmpireGameState>();
            State && State->Snapshot.Phase == EEmpireMatchPhase::InProgress)
        {
            bMatchMenuOpen = !bMatchMenuOpen;
        }
    }
}

void UEmpireRoomSubsystem::SetSelectedMapId(FString Id)
{
    SelectedMapId = Id.TrimStartAndEnd();
    if (SelectedMapId.IsEmpty())
    {
        SelectedMapId = TEXT("stonepass");
    }
}

void UEmpireRoomSubsystem::Host(bool bTraining)
{
    JoinDeadline = 0.0;
    RequestedEndpoint.Reset();
    Status.Reset();
    if (SelectedMapId.IsEmpty())
    {
        SelectedMapId = TEXT("stonepass");
    }
    const FString Options = bTraining
        ? FString::Printf(TEXT("EmpirePlayers=1?EmpireScenario=Rapid?EmpireMap=%s"), *SelectedMapId)
        : FString::Printf(TEXT("listen?EmpirePlayers=5?EmpireMap=%s"), *SelectedMapId);
    UGameplayStatics::OpenLevel(GetGameInstance(), FName(EmpireRoom::Map), true, Options);
}

bool UEmpireRoomSubsystem::Join(const FString& Host, const FString& Port)
{
    const FString Address = Host.TrimStartAndEnd();
    const FString Number = Port.TrimStartAndEnd();
    if (!IsDirectHost(Address))
    {
        Status = TEXT("Enter a LAN IPv4 address or host name, without a port or URL prefix.");
        return false;
    }
    if (Number.IsEmpty() || Number.Len() > 5)
    {
        Status = TEXT("Enter a UDP port from 1 to 65535.");
        return false;
    }
    for (const TCHAR C : Number)
    {
        if (!IsAsciiDigit(C))
        {
            Status = TEXT("Enter a UDP port from 1 to 65535.");
            return false;
        }
    }
    const int32 Value = FCString::Atoi(*Number);
    if (Value < 1 || Value > 65535)
    {
        Status = TEXT("Enter a UDP port from 1 to 65535.");
        return false;
    }
    return JoinEndpoint(FString::Printf(TEXT("%s:%d"), *Address, Value));
}

bool UEmpireRoomSubsystem::JoinEndpoint(const FString& Address)
{
    auto* Player = GetGameInstance()->GetFirstLocalPlayerController();
    if (!Player || Address.IsEmpty() || JoinDeadline > 0.0 || bRecovering)
    {
        return false;
    }
    RequestedEndpoint = Address;
    Status = FString::Printf(TEXT("Connecting to %s..."), *Address);
    JoinDeadline = FPlatformTime::Seconds() + 15.0;
    // Without an explicit scheme, FURL treats a single-label hostname as a protocol.
    Player->ClientTravel(FString::Printf(TEXT("unreal://%s"), *Address), TRAVEL_Absolute);
    return true;
}

bool UEmpireRoomSubsystem::Reconnect()
{
    if (LastSeat.TravelAddress.IsEmpty())
    {
        Status = TEXT("No saved seat to reconnect.");
        return false;
    }
    // NetworkFailure recovery opens the front menu asynchronously. An explicit reconnect
    // click must not wait on the recovery ticker, which can leave JoinEndpoint blocked.
    bRecovering = false;
    bReturnRequested = false;
    JoinDeadline = 0.0;
    if (!JoinEndpoint(LastSeat.TravelAddress))
    {
        Status = TEXT("Could not start reconnect. Wait a moment and try again.");
        return false;
    }
    return true;
}

void UEmpireRoomSubsystem::ForgetSeat()
{
    LastSeat = {};
}

void UEmpireRoomSubsystem::LeaveToFront()
{
    auto* World = GetGameInstance()->GetWorld();
    const auto* Host = Cast<AEmpirePlayerController>(GetGameInstance()->GetFirstLocalPlayerController());
    if (auto* Mode = World ? World->GetAuthGameMode<AEmpireGameMode>() : nullptr; Mode && Host)
    {
        Mode->CloseHostedRoom(*Host);
    }
    JoinDeadline = 0.0;
    RequestedEndpoint.Reset();
    Status.Reset();
    OpenFront();
}

void UEmpireRoomSubsystem::OpenFront()
{
    if (auto* World = GetGameInstance()->GetWorld())
    {
        if (const auto* Context = GetGameInstance()->GetWorldContext(); GEngine && Context && Context->PendingNetGame)
        {
            GEngine->CancelPending(World);
        }
        UGameplayStatics::OpenLevel(World, FName(EmpireRoom::Map), true, EmpireRoom::FrontOption);
    }
}

FGuid UEmpireRoomSubsystem::CredentialFor(const AEmpirePlayerController& Player) const
{
    const FString Endpoint = ConnectedEndpoint(Player);
    return !Endpoint.IsEmpty() && Endpoint == LastSeat.NetworkEndpoint ? LastSeat.Credential : FGuid{};
}

void UEmpireRoomSubsystem::RememberSeat(const AEmpirePlayerController& Player, const FGuid& Credential)
{
    FString Endpoint = ConnectedEndpoint(Player);
    if (!Endpoint.IsEmpty() && Credential.IsValid())
    {
        FString Destination = RequestedEndpoint.IsEmpty() ? Endpoint : MoveTemp(RequestedEndpoint);
        LastSeat = {MoveTemp(Endpoint), MoveTemp(Destination), Credential};
    }
    JoinDeadline = 0.0;
    RequestedEndpoint.Reset();
    Status.Reset();
}

void UEmpireRoomSubsystem::ReceiveRoomNotice(EEmpireRoomNotice Notice)
{
    RecoverToFront(EmpireRoom::Describe(Notice));
}

void UEmpireRoomSubsystem::NetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type,
    const FString& Error)
{
    const auto* Context = GetGameInstance()->GetWorldContext();
    const bool bPending = Driver && Context && Context->PendingNetGame && Context->PendingNetGame->NetDriver == Driver;
    if (!bPending && (!World || World->GetGameInstance() != GetGameInstance()))
    {
        return;
    }
    if (World && World->GetNetMode() == NM_ListenServer &&
        Type != ENetworkFailure::NetDriverListenFailure && Type != ENetworkFailure::NetDriverCreateFailure)
    {
        return; // A guest's departure must not send the host to the front menu.
    }
    if (bRecovering)
    {
        return; // Keep a more specific room notice already received on the owning controller.
    }

    constexpr EEmpireRoomNotice Notices[]{EEmpireRoomNotice::Full, EEmpireRoomNotice::Locked,
        EEmpireRoomNotice::ReconnectRejected, EEmpireRoomNotice::HostClosed, EEmpireRoomNotice::Unavailable};
    for (const auto Notice : Notices)
    {
        if (Error.Contains(EmpireRoom::Describe(Notice)))
        {
            ReceiveRoomNotice(Notice);
            return;
        }
    }

    if (Type == ENetworkFailure::NetDriverListenFailure || Type == ENetworkFailure::NetDriverCreateFailure)
    {
        RecoverToFront(TEXT("Could not open the LAN room. Check whether the UDP port is in use."));
    }
    else
    {
        RecoverToFront(LastSeat.Credential.IsValid() && JoinDeadline == 0.0
            ? TEXT("Connection to the host was lost. Reconnect if the room is still running.")
            : TEXT("Could not connect. Check the host, UDP port, and game version."));
    }
}

void UEmpireRoomSubsystem::TravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error)
{
    if (!bRecovering && World && World->GetGameInstance() == GetGameInstance())
    {
        RecoverToFront(TEXT("Could not load the room. Make sure both players have the same game version."));
    }
}

void UEmpireRoomSubsystem::RecoverToFront(FString Message)
{
    Status = MoveTemp(Message);
    JoinDeadline = 0.0;
    RequestedEndpoint.Reset();
    bRecovering = true;
}

bool UEmpireRoomSubsystem::TickTravel(float)
{
    if (JoinDeadline > 0.0 && FPlatformTime::Seconds() > JoinDeadline)
    {
        RecoverToFront(TEXT("Connection timed out. Check the host and UDP port, then try again."));
    }
    if (bRecovering)
    {
        const auto* World = GetGameInstance()->GetWorld();
        const auto* State = World ? World->GetGameState<AEmpireGameState>() : nullptr;
        const auto* Context = GetGameInstance()->GetWorldContext();
        if (State && State->Snapshot.bFrontMenu && Context && !Context->PendingNetGame && Context->TravelURL.IsEmpty())
        {
            bRecovering = false;
            bReturnRequested = false;
        }
        else if (!bReturnRequested && World)
        {
            bReturnRequested = true;
            OpenFront();
        }
    }
    return true;
}
