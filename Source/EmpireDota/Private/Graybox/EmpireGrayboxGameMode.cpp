#include "Graybox/EmpireGrayboxGameMode.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Graybox/EmpireGrayboxArena.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/EmpireGrayboxHUD.h"
#include "Graybox/EmpireMapCatalog.h"
#include "Kismet/GameplayStatics.h"
#include "Room/EmpireRoomSubsystem.h"

AEmpireGrayboxGameMode::AEmpireGrayboxGameMode()
{
    PlayerControllerClass = AEmpireGrayboxController::StaticClass();
    HUDClass = AEmpireGrayboxHUD::StaticClass();
}

void AEmpireGrayboxGameMode::InitGame(const FString& MapName, const FString& Options, FString& Error)
{
    const bool bNetworkMatch = GetNetMode() != NM_Standalone || IsRunningDedicatedServer() ||
        UGameplayStatics::HasOption(Options, TEXT("listen"));
    const auto* Instance = GetGameInstance();
    const auto* Room = Instance ? Instance->GetSubsystem<UEmpireRoomSubsystem>() : nullptr;
    bFrontMenu = !bNetworkMatch && Room && Room->WantsFrontMenu(*GetWorld(), Options);
    bManagedRoom = !bFrontMenu;
    RequiredPlayers = bNetworkMatch ? 5 : 1;
    const FString RequestedSize = UGameplayStatics::ParseOption(Options, TEXT("EmpirePlayers"));
    if (RequestedSize.Len() == 1 && RequestedSize[0] >= TEXT('1') && RequestedSize[0] <= TEXT('5'))
    {
        RequiredPlayers = RequestedSize[0] - TEXT('0');
    }
    bFiveSeatScenario = RequiredPlayers == 5 &&
        !UGameplayStatics::ParseOption(Options, TEXT("EmpireScenario")).Equals(TEXT("Rapid"), ESearchCase::IgnoreCase);
    SelectedMapId = UGameplayStatics::ParseOption(Options, TEXT("EmpireMap"));
    if (SelectedMapId.IsEmpty() && Room)
    {
        SelectedMapId = Room->GetSelectedMapId();
    }
    if (SelectedMapId.IsEmpty())
    {
        SelectedMapId = TEXT("stonepass");
    }
    EmpireMapCatalog::Refresh();

    Super::InitGame(MapName, Options, Error);
    if (bFrontMenu)
    {
        UE_LOG(LogTemp, Display, TEXT("EmpireDota front menu."));
    }
    else
    {
        UE_LOG(LogTemp, Display, TEXT("EmpireDota graybox lobby: map=%s; %d player(s); %s scenario."),
            *SelectedMapId, RequiredPlayers, bFiveSeatScenario ? TEXT("five-seat") : TEXT("rapid"));
    }
}

void AEmpireGrayboxGameMode::StartPlay()
{
    if (!bFrontMenu)
    {
        Arena = GetWorld()->SpawnActor<AEmpireGrayboxArena>();
    }
    Super::StartPlay();
}

bool AEmpireGrayboxGameMode::RebuildWorldForRound()
{
    auto* NewArena = GetWorld()->SpawnActor<AEmpireGrayboxArena>();
    if (!NewArena)
    {
        return false;
    }
    if (IsValid(Arena))
    {
        Arena->DestroyBoard();
    }
    Arena = NewArena;
    return true;
}
