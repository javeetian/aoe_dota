#pragma once

#include "EmpirePlayerController.h"
#include "Graybox/EmpireGrayboxTypes.h"
#include "InputCoreTypes.h"
#include "EmpireGrayboxController.generated.h"

struct FEmpireTeamSignal;

UCLASS()
class EMPIREDOTA_API AEmpireGrayboxController : public AEmpirePlayerController
{
    GENERATED_BODY()

public:
    AEmpireGrayboxController();

    DECLARE_EVENT_TwoParams(AEmpireGrayboxController, FWorldOrderResolved, EEmpireWorldAction, EEmpireCommandResult);
    FWorldOrderResolved& OnWorldOrderResolved() { return WorldOrderResolved; }

    UFUNCTION(Server, Reliable)
    void ServerIssueWorldOrder(const FEmpireWorldOrder& Order);

    UFUNCTION(Server, Reliable)
    void ServerPlaceRallyMarker(FIntPoint Cell);

    void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

protected:
    void BeginPlay() override;
    void SetupInputComponent() override;
    void PlayerTick(float DeltaSeconds) override;

private:
    friend class AEmpireGrayboxArena;
    friend class AEmpireGrayboxHUD;

    UFUNCTION(Client, Reliable)
    void ClientWorldOrderResolved(EEmpireWorldAction Action, EEmpireCommandResult Result);

    UFUNCTION(Client, Reliable)
    void ClientConstructionResolved(EEmpireCommandResult Result);

    UFUNCTION(Client, Reliable)
    void ClientRallyMarkerResolved(EEmpireCommandResult Result);

    UFUNCTION()
    void OnRuleCommandResolved(EEmpireCommandKind Kind, EEmpireCommandResult Result);

    const FEmpireMatchSnapshot* GetSnapshot() const;
    const FEmpirePlayerView* GetLocalPlayerView() const;
    const FEmpireTeamSignal* GetPriorityTeamSignal() const;
    AEmpireGrayboxPiece* PieceUnderCursor() const;
    bool CellUnderCursor(FIntPoint& Cell) const;
    bool CanSelect(const AEmpireGrayboxPiece& Piece) const;
    bool IsSelected(const AEmpireGrayboxPiece& Piece) const;
    bool IsInMatch() const;
    void Select(AEmpireGrayboxPiece* Piece);
    void SelectFarmer();
    void SelectArmy();
    void LeftPressed();
    void LeftReleased();
    void RightPressed();
    void ToggleBuild();
    void NumberPressed(FKey Key);
    void ToggleReady();
    void Train();
    void Research();
    void MarkRally();
    void FocusTeamSignal();
    void ZoomIn();
    void ZoomOut();
    void ShowFeedback(FString Message, bool bError = false);

    TArray<TWeakObjectPtr<AEmpireGrayboxPiece>> Selection;
    FVector Focus{-1390, 0, 0};
    float CameraDistance = 2350.0f;
    FVector2D DragStart = FVector2D::ZeroVector;
    bool bDragging = false;
    EEmpireFacility BuildChoice = EEmpireFacility::None;
    FWorldOrderResolved WorldOrderResolved;
    FString Feedback;
    double FeedbackUntil = 0.0;
    bool bFeedbackError = false;
};
