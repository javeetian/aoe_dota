#include "Graybox/EmpireGrayboxGameMode.h"

#include "Engine/World.h"
#include "Graybox/EmpireGrayboxArena.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/EmpireGrayboxHUD.h"
#include "Kismet/GameplayStatics.h"

AEmpireGrayboxGameMode::AEmpireGrayboxGameMode()
{
    PlayerControllerClass = AEmpireGrayboxController::StaticClass();
    HUDClass = AEmpireGrayboxHUD::StaticClass();
}

void AEmpireGrayboxGameMode::InitGame(const FString& MapName, const FString& Options, FString& Error)
{
    const bool bNetworkMatch = GetNetMode() != NM_Standalone || IsRunningDedicatedServer() ||
        UGameplayStatics::HasOption(Options, TEXT("listen"));
    RequiredPlayers = bNetworkMatch ? 5 : 1;
    const FString RequestedSize = UGameplayStatics::ParseOption(Options, TEXT("EmpirePlayers"));
    if (RequestedSize.Len() == 1 && RequestedSize[0] >= TEXT('1') && RequestedSize[0] <= TEXT('5'))
    {
        RequiredPlayers = RequestedSize[0] - TEXT('0');
    }
    bFiveSeatScenario = RequiredPlayers == 5 &&
        !UGameplayStatics::ParseOption(Options, TEXT("EmpireScenario")).Equals(TEXT("Rapid"), ESearchCase::IgnoreCase);

    Super::InitGame(MapName, Options, Error);
    UE_LOG(LogTemp, Display, TEXT("EmpireDota graybox lobby: %d player(s) required; %s scenario."),
        RequiredPlayers, bFiveSeatScenario ? TEXT("five-seat") : TEXT("rapid"));
}

void AEmpireGrayboxGameMode::StartPlay()
{
    Arena = GetWorld()->SpawnActor<AEmpireGrayboxArena>();
    Super::StartPlay();
}
