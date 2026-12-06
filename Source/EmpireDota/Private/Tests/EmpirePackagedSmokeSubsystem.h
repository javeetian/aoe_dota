#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "EmpirePackagedSmokeSubsystem.generated.h"

class AEmpireGameState;
class AEmpireGrayboxController;
class UWorld;
struct FEmpireMatchSnapshot;
struct FEmpirePlayerView;

// UHT registers the class in all configurations. Shipping never constructs it or compiles its driver.
UCLASS(NotBlueprintable)
class UEmpirePackagedSmokeSubsystem final : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    bool ShouldCreateSubsystem(UObject* Outer) const override;

#if !UE_BUILD_SHIPPING
    void Initialize(FSubsystemCollectionBase& Collection) override;
    void Deinitialize() override;

private:
    enum class EStep : uint8 { Lobby, Loadout, Match, Farmer, Delivery, Move, BuildStart, Build, Train, Outpost,
        Outcome, Rematch, Release };

    bool Tick(float DeltaSeconds);
    bool DriveSiege(UWorld& World, AEmpireGrayboxController& Player, const FEmpireMatchSnapshot& View,
        const FEmpirePlayerView& Seat);
    bool ObserveOutcome(UWorld& World, const AEmpireGameState& State, int32 PlayerId);
    bool VerifyRematch(UWorld& World, AEmpireGrayboxController& Player, const FEmpireMatchSnapshot& View);
    bool WaitFor(EStep Next, const TCHAR* Description, double Seconds = 35.0);
    bool Fail(const FString& Reason);

    FTSTicker::FDelegateHandle TickHandle;
    FString Tag;
    FString StopFile;
    FString RematchFile;
    EStep Step = EStep::Lobby;
    const TCHAR* StepName = TEXT("packaged network lobby");
    double Deadline = 0.0;
    int32 ListenPort = 0;
    int32 BuildingId = 0;
    int32 SoldierId = 0;
    int32 OutcomePlayerId = 0;
    int32 OutcomeRound = 0;
    bool bHost = false;
    bool bVictory = false;
    bool bSawBaseDamage = false;
    bool bRequestedRematch = false;
#endif
};
