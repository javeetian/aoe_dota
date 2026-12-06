#include "Graybox/EmpireGrayboxController.h"

#include "EmpireGameState.h"
#include "Engine/World.h"
#include "Graybox/EmpireBaseAlarm.h"
#include "Graybox/EmpireGrayboxHUD.h"
#include "Graybox/EmpireGrayboxPiece.h"

bool AEmpireGrayboxController::HandleTacticalPointer(const FVector2D& Cursor, bool bFocusMap)
{
    const auto* HUD = Cast<AEmpireGrayboxHUD>(GetHUD());
    TOptional<FVector> MapFocus;
    if (!HUD || !HUD->HitTestTactical(Cursor, MapFocus))
    {
        return false;
    }
    if (bFocusMap && MapFocus.IsSet())
    {
        Focus = MapFocus.GetValue();
    }
    return true;
}

void AEmpireGrayboxController::UseControlGroup(int32 Slot, bool bSave)
{
    if (bDirectView || !IsInMatch() || BuildChoice != EEmpireFacility::None)
    {
        return;
    }
    const auto IsOwnedUnit = [this](const TWeakObjectPtr<AEmpireGrayboxPiece>& Entry)
    {
        const auto* Unit = Entry.Get();
        return Unit && CanSelect(*Unit);
    };
    if (bSave)
    {
        LastRecalledGroup = INDEX_NONE;
        auto& Group = ControlGroups.FindOrAdd(Slot);
        Group = Selection.FilterByPredicate(IsOwnedUnit);
        ShowFeedback(Group.IsEmpty() ? FString::Printf(TEXT("Group %d cleared."), Slot + 1)
            : FString::Printf(TEXT("Group %d saved: %d units."), Slot + 1, Group.Num()));
        return;
    }

    auto* Group = ControlGroups.Find(Slot);
    if (Group)
    {
        Group->RemoveAll([&IsOwnedUnit](const auto& Entry) { return !IsOwnedUnit(Entry); });
    }
    if (!Group || Group->IsEmpty())
    {
        LastRecalledGroup = INDEX_NONE;
        ShowFeedback(FString::Printf(TEXT("Group %d is empty. Select your units and use Ctrl+%d to save."), Slot + 1, Slot + 1), true);
        return;
    }

    Selection = *Group;
    const double Now = GetWorld()->GetRealTimeSeconds();
    if (LastRecalledGroup == Slot && Now - LastGroupRecallTime <= 0.35)
    {
        FVector Center = FVector::ZeroVector;
        for (const auto& Unit : Selection)
        {
            Center += Unit->GetActorLocation();
        }
        Center /= Selection.Num();
        Focus = FVector(Center.X, Center.Y, 0);
        LastRecalledGroup = INDEX_NONE;
    }
    else
    {
        LastRecalledGroup = Slot;
        LastGroupRecallTime = Now;
    }
    ShowFeedback(FString::Printf(TEXT("Group %d: %d units selected."), Slot + 1, Group->Num()));
}

void AEmpireGrayboxController::ResetTacticalRound()
{
    ControlGroups.Reset();
    LastRecalledGroup = INDEX_NONE;
    BaseAlertUntil = INDEX_NONE;
}

void AEmpireGrayboxController::UpdateBaseAlert()
{
    const auto* State = GetWorld()->GetGameState<AEmpireGameState>();
    if (!State || GetMatchPlayerId() <= 0 || State->Snapshot.Phase != EEmpireMatchPhase::InProgress)
    {
        return;
    }
    const auto* Alert = State->FindTeamSignal(EEmpireTeamSignalKind::MainBaseUnderAttack, 0);
    if (!Alert || Alert->PublishedSecond > State->Snapshot.ElapsedSeconds || !Alert->IsActive(State->Snapshot.ElapsedSeconds))
    {
        return;
    }
    // The server refreshes one signal on repeated hits. Only play once per uninterrupted attack window.
    const bool bNewAttack = Alert->PublishedSecond >= BaseAlertUntil;
    BaseAlertUntil = FMath::Max(BaseAlertUntil, Alert->ExpiresAtSecond);
    if (bNewAttack && EmpireBaseAlarm::IsEnabled())
    {
        EmpireBaseAlarm::Play(this);
    }
}
