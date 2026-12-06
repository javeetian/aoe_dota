#include "Graybox/EmpireGrayboxArena.h"

#include "EmpireGameMode.h"
#include "Engine/World.h"
#include "Graybox/GrayboxMap.h"

namespace
{
empire::rules::UnitBonuses FindUnitBonuses(const UWorld* World, const FEmpirePieceState& Unit)
{
    if (World && Unit.Kind == EEmpirePieceKind::FriendlyUnit && Unit.RuleId > 0)
    {
        if (const auto* Mode = World->GetAuthGameMode<AEmpireGameMode>())
        {
            return Mode->GetUnitBonuses(Unit.RuleId);
        }
    }
    return {};
}
}

int32 AEmpireGrayboxArena::AttackDamageFor(const FEmpirePieceState& Attacker, const FEmpirePieceState& Defender) const
{
    return FindUnitBonuses(GetWorld(), Attacker).ApplyAttackDamage(
        EmpireGraybox::AttackDamage(Attacker, Defender), EmpireGraybox::IsMountedUnit(Defender));
}

double AEmpireGrayboxArena::MoveSpeedFor(const FEmpirePieceState& Unit) const
{
    return FindUnitBonuses(GetWorld(), Unit).ApplyMoveSpeed(EmpireGraybox::CombatStyle(Unit).Speed);
}

int32 AEmpireGrayboxArena::DamageAfterArmor(const FEmpirePieceState& Unit, int32 Amount) const
{
    return FindUnitBonuses(GetWorld(), Unit).ApplyArmor(Amount);
}

int32 AEmpireGrayboxArena::EscortDamageFor(const FEmpirePieceState& Guard, int32 Amount) const
{
    return FindUnitBonuses(GetWorld(), Guard).RedirectedDamage(Amount, EmpireGraybox::MaxEscortDamage);
}
