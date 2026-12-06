#pragma once

#include "GameFramework/HUD.h"
#include "EmpireGrayboxHUD.generated.h"

class AEmpireGrayboxController;
struct FEmpireMatchSnapshot;

UCLASS()
class AEmpireGrayboxHUD : public AHUD
{
    GENERATED_BODY()

public:
    void DrawHUD() override;

private:
    void DrawLobby(const AEmpireGrayboxController& Player, const FEmpireMatchSnapshot& View);
    void DrawMatch(const AEmpireGrayboxController& Player, const FEmpireMatchSnapshot& View);
    void DrawPieces(const AEmpireGrayboxController& Player);
    void DrawTeamSignals(const AEmpireGrayboxController& Player, int32 MatchSecond);
    void DrawCentered(const FString& Text, float LineY, FLinearColor Color, float Scale = 1.0f);
};
