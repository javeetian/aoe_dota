#include "Graybox/EmpireGrayboxController.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "Graybox/EmpireGrayboxArena.h"
#include "Graybox/EmpireGrayboxGameMode.h"

namespace
{
AEmpireGrayboxArena* AuthorityArena(const AEmpireGrayboxController& Player)
{
    auto* World = Player.GetWorld();
    auto* Mode = World ? World->GetAuthGameMode<AEmpireGrayboxGameMode>() : nullptr;
    return Mode ? Mode->GetArena() : nullptr;
}
}

bool AEmpireGrayboxController::EnterDirectView(AEmpireGrayboxPiece* Unit)
{
    if (!IsLocalController() || bDirectView || !IsInMatch() || !IsValid(Unit) ||
        Unit->GetWorld() != GetWorld() || !CanSelect(*Unit) || Unit->GetPiece().RuleId <= 0 ||
        DirectEpoch == MAX_int32)
    {
        return false;
    }

    // Focus and CameraDistance remain untouched; normal input is paused while in this view.
    bDragging = false;
    bDirectView = true;
    DirectUnit = Unit;
    DirectLook = FRotator(-10, 0, 0);
    SteerTime = 0.0f;
    bWasSteering = false;
    ApplyPointerMode();
    ServerSetDirectView(++DirectEpoch, Unit->GetPiece().RuleId);
    return bDirectView;
}

void AEmpireGrayboxController::ExitDirectView()
{
    if (!bDirectView)
    {
        return;
    }
    bDirectView = false;
    DirectUnit.Reset();
    bWasSteering = false;
    ApplyPointerMode();
    ServerSetDirectView(DirectEpoch, 0);
}

void AEmpireGrayboxController::ApplyPointerMode()
{
    bShowMouseCursor = !bDirectView;
    if (bDirectView)
    {
        FInputModeGameOnly Mode;
        Mode.SetConsumeCaptureMouseDown(false);
        SetInputMode(Mode);
    }
    else
    {
        FInputModeGameAndUI Mode;
        Mode.SetHideCursorDuringCapture(false);
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        SetInputMode(Mode);
    }
}

void AEmpireGrayboxController::LookDirectX(float Axis)
{
    if (bDirectView)
    {
        DirectLook.Yaw = FRotator::NormalizeAxis(DirectLook.Yaw + Axis * 0.16);
    }
}

void AEmpireGrayboxController::LookDirectY(float Axis)
{
    if (bDirectView)
    {
        DirectLook.Pitch = FMath::Clamp(DirectLook.Pitch + Axis * 0.16, -80.0, 80.0);
    }
}

void AEmpireGrayboxController::UpdateHiddenComponents(const FVector& ViewLocation,
    TSet<FPrimitiveComponentId>& HiddenComponents)
{
    Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);
    if (const auto* Unit = GetDirectViewUnit())
    {
        // Hide this body in the local view, never via replicated actor visibility.
        TInlineComponentArray<UPrimitiveComponent*> Primitives(Unit);
        for (const auto* Component : Primitives)
        {
            HiddenComponents.Add(Component->GetPrimitiveSceneId());
        }
    }
}

void AEmpireGrayboxController::TickDirectView(float DeltaSeconds)
{
    const auto* Unit = GetDirectViewUnit();
    if (!Unit || !IsInMatch() || !CanSelect(*Unit))
    {
        ExitDirectView();
        return;
    }

    constexpr float SampleInterval = 0.05f;
    SteerTime += DeltaSeconds;
    if (SteerTime < SampleInterval)
    {
        return;
    }
    SteerTime = FMath::Fmod(SteerTime, SampleInterval);
    const int32 Forward = IsInputKeyDown(EKeys::W) - IsInputKeyDown(EKeys::S);
    const int32 Right = IsInputKeyDown(EKeys::D) - IsInputKeyDown(EKeys::A);
    const bool bSteering = Forward != 0 || Right != 0;
    if (bSteering || bWasSteering)
    {
        const FVector2D Facing = FVector2D(1, 0).GetRotated(DirectLook.Yaw);
        const FVector2D Side(-Facing.Y, Facing.X);
        ServerSteerDirect(DirectEpoch, (Facing * Forward + Side * Right).GetSafeNormal());
    }
    bWasSteering = bSteering;
}

void AEmpireGrayboxController::ClearServerDirectView()
{
    if (HasAuthority() && ServerDirectUnit > 0)
    {
        if (auto* Arena = AuthorityArena(*this))
        {
            Arena->ReleaseDirect(*this, ServerDirectUnit);
        }
        ServerDirectUnit = 0;
    }
}

void AEmpireGrayboxController::ServerSetDirectView_Implementation(int32 Epoch, int32 UnitId)
{
    if (UnitId == 0)
    {
        if (Epoch == ServerDirectEpoch)
        {
            ClearServerDirectView();
        }
        return;
    }
    if (Epoch <= ServerDirectEpoch)
    {
        return;
    }

    ClearServerDirectView();
    ServerDirectEpoch = Epoch;
    auto* Arena = AuthorityArena(*this);
    const auto Result = Arena ? Arena->CanEnterDirect(*this, UnitId) : EEmpireCommandResult::WrongPhase;
    if (Result == EEmpireCommandResult::Accepted)
    {
        ServerDirectUnit = UnitId;
    }
    else
    {
        ClientDirectViewRejected(Epoch, Result);
    }
}

void AEmpireGrayboxController::ServerSteerDirect_Implementation(int32 Epoch, FVector2D Direction)
{
    if (Epoch == ServerDirectEpoch && ServerDirectUnit > 0)
    {
        if (auto* Arena = AuthorityArena(*this))
        {
            Arena->SteerDirect(*this, ServerDirectUnit, Direction);
        }
    }
}

void AEmpireGrayboxController::ServerAimDirect_Implementation(int32 Epoch, FVector_NetQuantizeNormal Aim)
{
    if (Epoch == ServerDirectEpoch && ServerDirectUnit > 0)
    {
        auto* Arena = AuthorityArena(*this);
        EEmpireWorldAction Action = EEmpireWorldAction::None;
        const auto Result = Arena ? Arena->AimDirect(*this, ServerDirectUnit, Aim, Action) : EEmpireCommandResult::WrongPhase;
        ClientWorldOrderResolved(Action, Result);
    }
}

void AEmpireGrayboxController::ClientDirectViewRejected_Implementation(int32 Epoch, EEmpireCommandResult)
{
    if (Epoch == DirectEpoch && bDirectView)
    {
        ExitDirectView();
        ShowFeedback(TEXT("That unit is no longer available for direct control."), true);
    }
}
