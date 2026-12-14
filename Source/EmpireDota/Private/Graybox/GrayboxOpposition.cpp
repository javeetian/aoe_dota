#include "Graybox/EmpireGrayboxArena.h"

#include "Algo/Count.h"
#include "Graybox/GrayboxMap.h"

void AEmpireGrayboxArena::StepRaid(int32 MatchSecond)
{
    const FEmpireMapScenario& Scenario = bFiveSeatScenario ? Layout.FiveSeat : Layout.Rapid;
    if (!bWarnedFirstRaid && MatchSecond >= Scenario.FirstRaidSecond - Scenario.WarningLead &&
        MatchSecond < Scenario.FirstRaidSecond)
    {
        bWarnedFirstRaid = true;
        NotifyRaidApproaching(Scenario.FirstRaidSecond - MatchSecond);
    }

    if (MatchSecond < NextRaidSecond)
    {
        return;
    }
    constexpr int32 EnemyCap = 8;
    const int32 Alive = Algo::CountIf(Agents, [](const auto& Entry)
    {
        const auto* Piece = Entry.Key.Get();
        return Piece && !Piece->IsActorBeingDestroyed() && Piece->GetPiece().Kind == EEmpirePieceKind::EnemyUnit &&
            Piece->GetPiece().Health > 0;
    });

    using enum EEmpireEnemyRole;
    // Raid spawns hug the enemy keep; offset from map enemy cell so mods relocate cleanly.
    const FIntPoint Keep = Layout.Enemy;
    if (bFiveSeatScenario)
    {
        constexpr EEmpireEnemyRole Roles[]{Militia, Cavalry, Archer, Militia};
        const FIntPoint Spawns[]{
            {Keep.X - 1, Keep.Y}, {Keep.X - 1, Keep.Y - 1}, {Keep.X - 1, Keep.Y + 1}, {Keep.X - 1, Keep.Y + 2}};
        const int32 WaveSize = NextRaidSecond == Scenario.FirstRaidSecond ? 3 : UE_ARRAY_COUNT(Roles);
        for (int32 Index = 0; Index < FMath::Min(WaveSize, EnemyCap - Alive); ++Index)
        {
            SpawnEnemy(Spawns[Index], Roles[Index], true);
        }
    }
    else if (Alive < EnemyCap)
    {
        SpawnEnemy({Keep.X - 1, Keep.Y - 1}, Militia, true);
    }
    NextRaidSecond = MatchSecond + Scenario.RaidInterval;
}

void AEmpireGrayboxArena::StepEnemy(AEmpireGrayboxPiece& Piece, FAgent& Agent, float Delta)
{
    using namespace EmpireGraybox;
    using enum EEmpireWorldAction;
    const auto EnemyRole = Piece.GetPiece().EnemyRole;
    const auto From = ToCell(Piece.GetActorLocation());
    if (!bFiveSeatScenario)
    {
        // Keep the quick scenario's single, base-bound raider and simple home sentry.
        if (!Agent.bRaider && Agent.Action == None)
        {
            if (auto* Target = NearbyFriendly(From, 2))
            {
                Agent.Action = Attack;
                Agent.Target = Target;
                Agent.bHasPath = false;
            }
        }
        return;
    }

    // The infantry makes the raid a base threat even when the flankers find other targets.
    if (Agent.bRaider && EnemyRole == EEmpireEnemyRole::Militia)
    {
        return;
    }
    Agent.DecisionCooldown -= Delta;
    if (Agent.DecisionCooldown > 0.0f && (Agent.Action != Attack || Agent.Target.IsValid()))
    {
        return;
    }
    Agent.DecisionCooldown = 0.35f;

    auto* Target = EnemyTarget(From, EnemyRole, Agent);
    if (!Target && Agent.bRaider)
    {
        Target = MainBase.Get();
    }
    if (Target)
    {
        if (Agent.Action != Attack || Agent.Target.Get() != Target)
        {
            Agent.Action = Attack;
            Agent.Target = Target;
            Agent.bHasPath = false;
        }
    }
    else if (Agent.Action != Move)
    {
        Agent.Action = From == Agent.Destination ? None : Move;
        Agent.Target.Reset();
        Agent.bHasPath = false;
    }
}

AEmpireGrayboxPiece* AEmpireGrayboxArena::EnemyTarget(FIntPoint From, EEmpireEnemyRole EnemyRole, const FAgent& Agent) const
{
    using namespace EmpireGraybox;
    const int32 Sight = EnemyRole == EEmpireEnemyRole::Archer ? 6 : EnemyRole == EEmpireEnemyRole::Cavalry ? 5 : 3;
    constexpr int32 DefenderLeash = 4;
    int32 BestPriority = MAX_int32;
    int32 BestDistance = MAX_int32;
    AEmpireGrayboxPiece* Best = nullptr;
    for (const auto& Entry : FriendlyUnits)
    {
        auto* Piece = Entry.Value.Get();
        if (!Piece || Piece->IsActorBeingDestroyed() || Piece->GetPiece().Health <= 0)
        {
            continue;
        }
        const auto Cell = ToCell(Piece->GetActorLocation());
        const int32 Range = Distance(From, Cell);
        if (Range > Sight || (!Agent.bRaider && Distance(Agent.Destination, Cell) > DefenderLeash) || !HasLine(From, Cell))
        {
            continue;
        }

        const auto Unit = Piece->GetPiece().Unit;
        int32 Priority = 0;
        if (EnemyRole == EEmpireEnemyRole::Cavalry)
        {
            if (Unit != EEmpireUnitType::Farmer && Range > 2)
            {
                continue;
            }
            // A nearby spear can screen the cavalry; otherwise the raider hunts workers.
            Priority = Unit == EEmpireUnitType::Spearman ? 0 : Unit == EEmpireUnitType::Farmer ? 1 : 2;
        }
        else if (EnemyRole == EEmpireEnemyRole::Archer)
        {
            // Threaten siege and back-line attackers before spending arrows on the front line.
            Priority = Unit == EEmpireUnitType::Ram || Unit == EEmpireUnitType::Archer ? 0 :
                Unit == EEmpireUnitType::Guard ? 2 : 1;
        }

        if (!Best || Priority < BestPriority || (Priority == BestPriority &&
            (Range < BestDistance || (Range == BestDistance && Entry.Key < Best->GetPiece().RuleId))))
        {
            Best = Piece;
            BestPriority = Priority;
            BestDistance = Range;
        }
    }
    return Best;
}
