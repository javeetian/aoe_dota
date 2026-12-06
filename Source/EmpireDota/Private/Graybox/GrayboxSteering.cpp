#include "Graybox/EmpireGrayboxArena.h"

#include "EmpireGameMode.h"
#include "Engine/World.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/GrayboxMap.h"

AEmpireGrayboxPiece* AEmpireGrayboxArena::DirectBody(int32 UnitId) const
{
    const auto* Entry = FriendlyUnits.Find(UnitId);
    auto* Unit = Entry ? Entry->Get() : nullptr;
    return Unit && !Unit->IsActorBeingDestroyed() && Unit->GetPiece().Health > 0 ? Unit : nullptr;
}

EEmpireCommandResult AEmpireGrayboxArena::CanEnterDirect(const AEmpireGrayboxController& Player, int32 UnitId) const
{
    using enum EEmpireCommandResult;
    const auto* View = Snapshot();
    const auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGameMode>();
    if (!HasAuthority() || !Mode || !View || View->Phase != EEmpireMatchPhase::InProgress)
    {
        return WrongPhase;
    }
    return Mode->CanCommandUnit(&Player, UnitId) && DirectBody(UnitId) ? Accepted : NotOwned;
}

void AEmpireGrayboxArena::SteerDirect(AEmpireGrayboxController& Player, int32 UnitId, FVector2D Direction)
{
    if (CanEnterDirect(Player, UnitId) != EEmpireCommandResult::Accepted ||
        Direction.ContainsNaN() || Direction.SizeSquared() > 1.01 || IsBusyFarmer(UnitId, *Snapshot()))
    {
        return;
    }
    auto* Body = DirectBody(UnitId);
    auto* Agent = Agents.Find(Body);
    if (!Agent)
    {
        return;
    }
    if (Direction.IsNearlyZero())
    {
        ReleaseDirect(Player, UnitId);
        return;
    }

    // Taking an actual movement action interrupts only this unit's current tactical task.
    Agent->Action = EEmpireWorldAction::None;
    Agent->Target.Reset();
    Agent->Issuer.Reset();
    Agent->bHasPath = false;
    Agent->WorkTime = 0.0f;
    Agent->Steering = Direction.GetClampedToMaxSize(1.0);
    Agent->SteeringUntil = GetWorld()->GetTimeSeconds() + 0.45;
    Agent->SteeringPlayer = &Player;
    SetEscortTarget(*Body, 0);
}

void AEmpireGrayboxArena::ReleaseDirect(const AEmpireGrayboxController& Player, int32 UnitId)
{
    if (auto* Body = DirectBody(UnitId))
    {
        if (auto* Agent = Agents.Find(Body); Agent && Agent->SteeringPlayer.Get(true) == &Player)
        {
            Agent->SteeringPlayer.Reset();
            Agent->Steering = FVector2D::ZeroVector;
            Agent->SteeringUntil = 0.0;
        }
    }
}

bool AEmpireGrayboxArena::StepSteering(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta)
{
    if (Agent.Steering.IsNearlyZero())
    {
        return false;
    }
    const auto* Player = Agent.SteeringPlayer.Get();
    const auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGameMode>();
    if (!Player || !Mode || !Mode->CanCommandUnit(Player, Piece.GetPiece().RuleId) ||
        GetWorld()->GetTimeSeconds() >= Agent.SteeringUntil)
    {
        Agent.SteeringPlayer.Reset();
        Agent.Steering = FVector2D::ZeroVector;
        return false;
    }

    // Fixed small substeps, with footprint checks on both axes to prevent crossing corners or thin cells.
    const double Distance = EmpireGraybox::CombatStyle(Piece.GetPiece()).Speed * Delta;
    const int32 Count = FMath::Max(1, FMath::CeilToInt(Distance / 16.0));
    const FVector2D Step = Agent.Steering * (Distance / Count);
    FVector Location = Piece.GetActorLocation();
    auto CanStand = [this](const FVector& Point)
    {
        constexpr double Margin = 21.0;
        for (const double X : {-Margin, Margin})
        {
            for (const double Y : {-Margin, Margin})
            {
                if (!IsPassable(EmpireGraybox::ToCell(Point + FVector(X, Y, 0))))
                {
                    return false;
                }
            }
        }
        return true;
    };
    for (int32 Index = 0; Index < Count; ++Index)
    {
        if (const FVector Next = Location + FVector(Step.X, 0, 0); CanStand(Next))
        {
            Location = Next;
        }
        if (const FVector Next = Location + FVector(0, Step.Y, 0); CanStand(Next))
        {
            Location = Next;
        }
    }
    Piece.SetActorLocation(Location);
    return true;
}

EEmpireCommandResult AEmpireGrayboxArena::AimDirect(AEmpireGrayboxController& Player, int32 UnitId,
    FVector Aim, EEmpireWorldAction& Action)
{
    using enum EEmpireCommandResult;
    using namespace EmpireGraybox;
    const auto Allowed = CanEnterDirect(Player, UnitId);
    if (Allowed != Accepted)
    {
        return Allowed;
    }
    if (Aim.ContainsNaN() || FMath::Abs(Aim.SizeSquared() - 1.0) > 0.01)
    {
        return InvalidTarget;
    }
    auto* Body = DirectBody(UnitId);
    auto* Agent = Agents.Find(Body);
    if (!Agent)
    {
        return InvalidTarget;
    }
    const EEmpireUnitType Type = Body->GetPiece().Unit;
    const FVector Eye = Body->GetActorLocation() + FVector(0, 0, EyeHeight(Type));
    const double RayLength = CellSize * (CombatStyle(Body->GetPiece()).Reach + 1.5);
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(EmpireDirectAim), false, Body);
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Aim * RayLength, ECC_Visibility, Query))
    {
        return InvalidTarget;
    }
    auto* Target = Cast<AEmpireGrayboxPiece>(Hit.GetActor());
    if (!Target || Target->GetOwner() != this || Target->IsActorBeingDestroyed())
    {
        return InvalidTarget;
    }
    const auto& State = Target->GetPiece();
    if (Type == EEmpireUnitType::Farmer && State.Kind == EEmpirePieceKind::Resource)
    {
        Action = EEmpireWorldAction::Gather;
    }
    else if (Type == EEmpireUnitType::Farmer && State.Kind == EEmpirePieceKind::FriendlyBase)
    {
        Action = EEmpireWorldAction::Deliver;
    }
    else if (Type == EEmpireUnitType::Guard && State.Kind == EEmpirePieceKind::FriendlyUnit)
    {
        Action = EEmpireWorldAction::Escort;
    }
    else if (Type != EEmpireUnitType::Farmer)
    {
        Action = EEmpireWorldAction::Attack;
        return Strike(*Body, *Agent, *Target);
    }
    else
    {
        return InvalidTarget;
    }

    const auto From = ToCell(Body->GetActorLocation());
    const auto To = ToCell(Target->GetActorLocation());
    if (Distance(From, To) > 2 || !HasLine(From, To))
    {
        return InvalidTarget;
    }
    FEmpireWorldOrder Order;
    Order.Action = Action;
    Order.UnitIds.Add(UnitId);
    Order.Target = Target;
    return IssueOrder(Player, Order);
}
