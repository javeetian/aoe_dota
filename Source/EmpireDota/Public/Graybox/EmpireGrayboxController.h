#pragma once

#include "EmpirePlayerController.h"
#include "Engine/NetSerialization.h"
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

    UFUNCTION(Server, Reliable)
    void ServerSetDirectView(int32 Epoch, int32 UnitId);

    UFUNCTION(Server, Unreliable)
    void ServerSteerDirect(int32 Epoch, FVector2D Direction);

    UFUNCTION(Server, Reliable)
    void ServerAimDirect(int32 Epoch, FVector_NetQuantizeNormal Aim);

    // Local view only. Entering does not assign or cancel a world order.
    bool EnterDirectView(AEmpireGrayboxPiece* Unit);
    void ExitDirectView();
    AEmpireGrayboxPiece* GetDirectViewUnit() const { return DirectUnit.Get(); }

    void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
    void UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents) override;
    FString GetRoomFeedback() const;

protected:
    void BeginPlay() override;
    void EndPlay(const EEndPlayReason::Type Reason) override;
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

    UFUNCTION(Client, Reliable)
    void ClientDirectViewRejected(int32 Epoch, EEmpireCommandResult Result);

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
    void NationPressed(FKey Key);
    void SaveControlGroup(FKey Key);
    void UseControlGroup(int32 Slot, bool bSave);
    bool HandleTacticalPointer(const FVector2D& Cursor, bool bFocusMap = false);
    void ResetTacticalRound();
    void UpdateBaseAlert();
    void ToggleReady();
    void ToggleRoomMenu();
    void TrainPrimary();
    void TrainSecondary();
    void TrainAtSlot(int32 Slot);
    void ResearchPrimary();
    void ResearchSecondary();
    void ResearchAtIndex(int32 Slot);
    void MarkRally();
    void FocusTeamSignal();
    void ZoomWheel(float Delta);
    void ZoomIn();
    void ZoomOut();
    void LookDirectX(float Axis);
    void LookDirectY(float Axis);
    void TickDirectView(float DeltaSeconds);
    void ApplyPointerMode();
    void ClearServerDirectView();
    void ShowFeedback(FString Message, bool bError = false);

    TArray<TWeakObjectPtr<AEmpireGrayboxPiece>> Selection;
    TWeakObjectPtr<AEmpireGrayboxPiece> DirectUnit;
    FRotator DirectLook = FRotator::ZeroRotator;
    float SteerTime = 0.0f;
    int32 DirectEpoch = 0;
    int32 ServerDirectEpoch = 0;
    int32 ServerDirectUnit = 0;
    bool bDirectView = false;
    bool bWasSteering = false;
    TMap<int32, TArray<TWeakObjectPtr<AEmpireGrayboxPiece>>> ControlGroups;
    int32 LastRecalledGroup = INDEX_NONE;
    double LastGroupRecallTime = 0.0;
    int32 BaseAlertUntil = INDEX_NONE;
    FVector Focus{-1390, 0, 0};
    float CameraDistance = 2350.0f;
    FVector2D DragStart = FVector2D::ZeroVector;
    bool bDragging = false;
    EEmpireFacility BuildChoice = EEmpireFacility::None;
    FWorldOrderResolved WorldOrderResolved;
    FString Feedback;
    double FeedbackUntil = 0.0;
    bool bFeedbackError = false;
    int32 PresentedRound = 1;
};
