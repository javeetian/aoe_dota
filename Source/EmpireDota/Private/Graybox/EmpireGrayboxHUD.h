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
    // A hit on the map has a camera destination; the rest of the panel just blocks world input.
    bool HitTestTactical(const FVector2D& Cursor, TOptional<FVector>& MapFocus) const;

private:
    void DrawLobby(const AEmpireGrayboxController& Player, const FEmpireMatchSnapshot& View);
    void DrawMatch(const AEmpireGrayboxController& Player, const FEmpireMatchSnapshot& View);
    void DrawPieces(const AEmpireGrayboxController& Player);
    void DrawTeamSignals(const AEmpireGrayboxController& Player, int32 MatchSecond);
    void DrawTacticalPanels(const AEmpireGrayboxController& Player, const FEmpireMatchSnapshot& View);
    void DrawCentered(const FString& Text, float LineY, FLinearColor Color, float Scale = 1.0f);

    FBox2D MapPanelBounds{ForceInit};
    FBox2D MapBounds{ForceInit};
    FBox2D TeamBounds{ForceInit};
    TOptional<FBox2D> CoachBounds;
    bool bTacticalPanelsDrawn = false;
};
