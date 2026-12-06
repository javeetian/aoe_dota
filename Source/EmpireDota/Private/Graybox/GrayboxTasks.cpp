#include "Graybox/EmpireGrayboxArena.h"

#include "EmpireGameMode.h"
#include "Engine/World.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/GrayboxMap.h"

void AEmpireGrayboxArena::StepAgent(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta)
{
    Agent.AttackCooldown = FMath::Max(0.0f, Agent.AttackCooldown - Delta);
    if (StepSteering(Piece, Agent, Delta))
    {
        return;
    }
    if (Piece.GetPiece().Kind == EEmpirePieceKind::EnemyUnit)
    {
        StepEnemy(Piece, Agent, Delta);
    }

    switch (Agent.Action)
    {
    case EEmpireWorldAction::Move:
        if (Travel(Piece, Agent, Agent.Destination, 0, Delta) != ETravel::Moving)
        {
            Agent.Action = EEmpireWorldAction::None;
        }
        break;
    case EEmpireWorldAction::Gather:
        StepGather(Piece, Agent, Delta);
        break;
    case EEmpireWorldAction::Deliver:
        if (DeliverCargo(Piece, Agent, Delta) != ETravel::Moving)
        {
            Agent.Action = EEmpireWorldAction::None;
        }
        break;
    case EEmpireWorldAction::Construct:
        StepConstruction(Piece, Agent, Delta);
        break;
    case EEmpireWorldAction::Attack:
        StepAttack(Piece, Agent, Delta);
        break;
    case EEmpireWorldAction::Escort:
        StepEscort(Piece, Agent, Delta);
        break;
    default:
        break;
    }
}

AEmpireGrayboxArena::ETravel AEmpireGrayboxArena::DeliverCargo(
    AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta)
{
    auto State = Piece.GetPiece();
    const auto* Base = MainBase.Get();
    if (!Base || Base->GetPiece().Health <= 0)
    {
        return ETravel::Blocked;
    }
    const ETravel Status = Travel(Piece, Agent, EmpireGraybox::Home, 1, Delta);
    if (Status != ETravel::Arrived || State.CarriedAmount <= 0)
    {
        return Status;
    }

    FEmpireResources Cargo;
    switch (State.CarriedResource)
    {
    case EEmpireResourceKind::Food: Cargo.Food = State.CarriedAmount; break;
    case EEmpireResourceKind::Wood: Cargo.Wood = State.CarriedAmount; break;
    case EEmpireResourceKind::Gold: Cargo.Gold = State.CarriedAmount; break;
    default: return ETravel::Blocked;
    }
    auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGameMode>();
    if (!Mode || !Mode->ReportResourceDelivered(Cargo))
    {
        return ETravel::Blocked;
    }
    State.CarriedAmount = 0;
    State.CarriedResource = EEmpireResourceKind::None;
    Piece.SetPiece(State);
    Agent.bHasPath = false;
    return ETravel::Arrived;
}

void AEmpireGrayboxArena::StepGather(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta)
{
    auto Worker = Piece.GetPiece();
    if (Worker.CarriedAmount > 0)
    {
        if (DeliverCargo(Piece, Agent, Delta) == ETravel::Blocked)
        {
            Agent.Action = EEmpireWorldAction::None;
        }
        return;
    }

    auto* Node = Agent.Target.Get();
    const auto* View = Snapshot();
    if (!Node || !View || Node->GetPiece().ResourceLeft <= 0)
    {
        Agent.Action = EEmpireWorldAction::None;
        return;
    }
    const ETravel Status = Travel(Piece, Agent, EmpireGraybox::ToCell(Node->GetActorLocation()), 1, Delta);
    if (Status == ETravel::Blocked)
    {
        Agent.Action = EEmpireWorldAction::None;
    }
    if (Status != ETravel::Arrived)
    {
        return;
    }

    Agent.WorkTime += Delta;
    if (Agent.WorkTime >= 1.15f)
    {
        auto Resource = Node->GetPiece();
        Worker.CarriedAmount = FMath::Min(Resource.ResourceLeft, View->FarmerCarryCapacity);
        Worker.CarriedResource = Resource.Resource;
        Resource.ResourceLeft -= Worker.CarriedAmount;
        Node->SetPiece(Resource);
        Piece.SetPiece(Worker);
        Agent.WorkTime = 0;
        Agent.bHasPath = false;
    }
}

void AEmpireGrayboxArena::StepConstruction(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta)
{
    using enum EEmpireCommandResult;
    const int32 OwnerId = Piece.GetPiece().PlayerId;
    auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGameMode>();
    auto* Plot = Agent.Target.Get();
    EEmpireCommandResult Result = InvalidTarget;
    if (Mode && Plot && Plot->GetPiece().Kind == EEmpirePieceKind::Plot)
    {
        const ETravel Status = Travel(Piece, Agent, EmpireGraybox::ToCell(Plot->GetActorLocation()), 1, Delta);
        if (Status == ETravel::Moving)
        {
            return;
        }
        if (Status == ETravel::Arrived)
        {
            const int32 BuildingId = Mode->BeginOrderedConstruction(OwnerId, Piece.GetPiece().RuleId, Agent.BuildType, Result);
            if (BuildingId > 0)
            {
                // This actor already owns the plot; no subsequent spawn can fail after payment.
                FEmpirePieceState Building;
                Building.Kind = EEmpirePieceKind::Facility;
                Building.Facility = Agent.BuildType;
                Building.RuleId = BuildingId;
                Building.Health = Building.MaxHealth = Agent.BuildType == EEmpireFacility::Castle ? 230 : 140;
                Building.bConstructing = true;
                Plot->SetPiece(Building);
            }
        }
    }
    Agent.Action = EEmpireWorldAction::None;
    if (auto* Player = Mode ? Cast<AEmpireGrayboxController>(Mode->FindConnectedController(OwnerId)) : nullptr)
    {
        Player->ClientConstructionResolved(Result);
    }
}

void AEmpireGrayboxArena::StepAttack(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta)
{
    using namespace EmpireGraybox;
    auto* Target = Agent.Target.Get();
    if (!Target || Target->IsActorBeingDestroyed() || Target->GetPiece().Health <= 0)
    {
        Agent.Action = EEmpireWorldAction::None;
        return;
    }

    const auto Style = CombatStyle(Piece.GetPiece());
    const ETravel Status = Travel(Piece, Agent, ToCell(Target->GetActorLocation()), Style.Reach, Delta);
    if (Status == ETravel::Blocked)
    {
        Agent.Action = EEmpireWorldAction::None;
    }
    if (Status == ETravel::Arrived)
    {
        Strike(Piece, Agent, *Target);
    }
}

EEmpireCommandResult AEmpireGrayboxArena::Strike(AEmpireGrayboxPiece& Piece, FAgent& Agent, AEmpireGrayboxPiece& Target)
{
    using enum EEmpireCommandResult;
    using namespace EmpireGraybox;
    const auto& Attacker = Piece.GetPiece();
    const auto& Defender = Target.GetPiece();
    const bool bFriendly = Attacker.Kind == EEmpirePieceKind::FriendlyUnit;
    const bool bLegalTarget = bFriendly
        ? Defender.Kind == EEmpirePieceKind::EnemyUnit || Defender.Kind == EEmpirePieceKind::EnemyBase ||
            Defender.Kind == EEmpirePieceKind::Outpost
        : Defender.Kind == EEmpirePieceKind::FriendlyUnit || Defender.Kind == EEmpirePieceKind::FriendlyBase ||
            Defender.Kind == EEmpirePieceKind::Facility;
    const auto Style = CombatStyle(Attacker);
    const FIntPoint From = ToCell(Piece.GetActorLocation());
    const FIntPoint To = ToCell(Target.GetActorLocation());
    if (!bLegalTarget || Defender.Health <= 0 || Style.Damage <= 0 || Distance(From, To) > Style.Reach ||
        !HasLine(From, To))
    {
        return InvalidTarget;
    }
    if (Agent.AttackCooldown > 0.0f)
    {
        return Busy;
    }
    Piece.MulticastPlayAttackCue(Target.GetActorLocation());
    Damage(Target, AttackDamage(Attacker, Defender), Style.Reach > 1);
    Agent.AttackCooldown = Style.AttackInterval;
    return Accepted;
}

void AEmpireGrayboxArena::StepEscort(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta)
{
    const auto* Target = Agent.Target.Get();
    if (!Target || Target->IsActorBeingDestroyed() || Target->GetPiece().Health <= 0 ||
        Travel(Piece, Agent, EmpireGraybox::ToCell(Target->GetActorLocation()), 1, Delta) == ETravel::Blocked)
    {
        Agent.Action = EEmpireWorldAction::None;
        Agent.Target.Reset();
        SetEscortTarget(Piece, 0);
    }
}

void AEmpireGrayboxArena::SetEscortTarget(AEmpireGrayboxPiece& Guard, int32 RuleId)
{
    auto State = Guard.GetPiece();
    if (State.EscortTargetId != RuleId)
    {
        State.EscortTargetId = RuleId;
        Guard.SetPiece(State);
    }
}

AEmpireGrayboxPiece* AEmpireGrayboxArena::EscortFor(const AEmpireGrayboxPiece& Target) const
{
    using namespace EmpireGraybox;
    const auto TargetCell = ToCell(Target.GetActorLocation());
    int32 BestDistance = EscortRadius + 1;
    AEmpireGrayboxPiece* Best = nullptr;
    for (const auto& Entry : FriendlyUnits)
    {
        auto* Guard = Entry.Value.Get();
        if (!Guard || Guard->IsActorBeingDestroyed() || Guard->GetPiece().Unit != EEmpireUnitType::Guard ||
            Guard->GetPiece().Health <= 0)
        {
            continue;
        }
        const auto* Agent = Agents.Find(Guard);
        if (!Agent || Agent->Action != EEmpireWorldAction::Escort || Agent->Target.Get() != &Target)
        {
            continue;
        }
        const auto GuardCell = ToCell(Guard->GetActorLocation());
        const int32 Range = Distance(GuardCell, TargetCell);
        if ((Range < BestDistance || (Range == BestDistance && Best && Entry.Key < Best->GetPiece().RuleId)) &&
            HasLine(GuardCell, TargetCell))
        {
            Best = Guard;
            BestDistance = Range;
        }
    }
    return Best;
}

AEmpireGrayboxPiece* AEmpireGrayboxArena::NearbyFriendly(FIntPoint From, int32 Reach) const
{
    AEmpireGrayboxPiece* Best = nullptr;
    int32 BestDistance = Reach + 1;
    for (const auto& Entry : FriendlyUnits)
    {
        auto* Piece = Entry.Value.Get();
        if (Piece && Piece->GetPiece().Health > 0)
        {
            const FIntPoint Cell = EmpireGraybox::ToCell(Piece->GetActorLocation());
            const int32 Distance = EmpireGraybox::Distance(From, Cell);
            if ((Distance < BestDistance || (Distance == BestDistance && Best &&
                Piece->GetPiece().RuleId < Best->GetPiece().RuleId)) && HasLine(From, Cell))
            {
                Best = Piece;
                BestDistance = Distance;
            }
        }
    }
    return Best;
}

void AEmpireGrayboxArena::StepOutpost(float Delta)
{
    const auto* Tower = Sentry.Get();
    if (Tower && Tower->GetPiece().Health > 0)
    {
        OutpostCooldown = FMath::Max(0.0f, OutpostCooldown - Delta);
        if (OutpostCooldown <= 0.0f)
        {
            const auto& Scenario = EmpireGraybox::ScenarioFor(bFiveSeatScenario);
            if (auto* Target = NearbyFriendly(EmpireGraybox::Outpost, Scenario.OutpostReach))
            {
                Damage(*Target, Scenario.OutpostDamage, true);
                OutpostCooldown = 1.15f;
            }
        }
    }
}

void AEmpireGrayboxArena::Damage(AEmpireGrayboxPiece& Target, int32 Amount, bool bRanged)
{
    auto State = Target.GetPiece();
    auto* Mode = GetWorld()->GetAuthGameMode<AEmpireGameMode>();
    const auto* View = Snapshot();
    if (State.Health <= 0 || Amount <= 0 || !Mode || !View || View->Phase != EEmpireMatchPhase::InProgress)
    {
        return;
    }
    if (State.Kind == EEmpirePieceKind::FriendlyUnit)
    {
        if (const auto* Unit = View->Units.FindByPredicate([Id = State.RuleId](const FEmpireUnitView& U)
            { return U.UnitId == Id; }))
        {
            Amount = FMath::Max(1, Amount - Unit->ArmorBonus);
        }
        if (bRanged && Amount >= 2)
        {
            if (auto* Guard = EscortFor(Target))
            {
                // Only one nearby escort absorbs part of this hit; redirected damage cannot trigger another escort.
                const int32 Redirected = FMath::Min(EmpireGraybox::MaxEscortDamage, Amount / 2);
                Damage(*Guard, Redirected, false);
                Amount -= Redirected;
            }
        }
    }
    State.Health = FMath::Max(0, State.Health - Amount);
    Target.SetPiece(State);
    if (State.Health > 0)
    {
        if (State.Kind == EEmpirePieceKind::FriendlyBase)
        {
            NotifyMainBaseHit(Target.GetActorLocation());
        }
        return;
    }

    switch (State.Kind)
    {
    case EEmpirePieceKind::EnemyBase:
        Mode->ReportEnemyBaseDestroyed();
        break;
    case EEmpirePieceKind::FriendlyBase:
    case EEmpirePieceKind::Facility:
        Mode->ReportFriendlyBuildingDestroyed(State.RuleId);
        break;
    case EEmpirePieceKind::FriendlyUnit:
        Mode->ReportUnitDied(State.RuleId);
        Target.Destroy();
        break;
    case EEmpirePieceKind::Outpost:
        BlockedCells.Remove(EmpireGraybox::Outpost);
        Target.Destroy();
        break;
    case EEmpirePieceKind::EnemyUnit:
        Target.Destroy();
        break;
    default:
        break;
    }
}
