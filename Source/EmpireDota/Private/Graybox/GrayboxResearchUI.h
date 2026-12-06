#pragma once

#include "Containers/StringConv.h"
#include "Graybox/EmpireGrayboxTypes.h"
#include "Rules/RulesCatalog.h"

namespace EmpireGraybox
{
using empire::rules::catalog::TechnologyDefinition;

inline constexpr const TCHAR* ResearchPrompt = TEXT("U research at Main Base / your troop's facility");

inline const TechnologyDefinition* ResearchForSelection(const FEmpirePieceState& State, EEmpireUnitType Troop)
{
    using namespace empire::rules;
    if (State.RuleId <= 0 || State.Health <= 0)
    {
        return nullptr;
    }

    switch (State.Kind)
    {
    case EEmpirePieceKind::FriendlyBase:
        return catalog::ResearchFor(Facility::MainBase, static_cast<UnitType>(Troop));
    case EEmpirePieceKind::Facility:
        return catalog::ResearchFor(static_cast<Facility>(State.Facility), static_cast<UnitType>(Troop));
    default:
        return nullptr;
    }
}

inline FString ResearchName(EEmpireTechnology Type)
{
    using namespace empire::rules;
    const auto* Upgrade = catalog::Find(catalog::Technologies, static_cast<Technology>(Type));
    return Upgrade ? FString(UTF8_TO_TCHAR(Upgrade->Name)) : FString(TEXT("Research"));
}

inline FString ResearchEffect(const TechnologyDefinition& Upgrade)
{
    const auto& Bonus = Upgrade.Bonuses;
    if (Upgrade.CarryBonus > 0) { return FString::Printf(TEXT("+%d farmer carry"), Upgrade.CarryBonus); }
    if (Bonus.Armor > 0) { return FString::Printf(TEXT("+%d armor"), Bonus.Armor); }
    if (Bonus.MountedDamage > 0) { return FString::Printf(TEXT("+%d damage vs mounted"), Bonus.MountedDamage); }
    if (Bonus.AttackDamage > 0) { return FString::Printf(TEXT("+%d damage"), Bonus.AttackDamage); }
    if (Bonus.MoveSpeedPercent > 0) { return FString::Printf(TEXT("+%d%% speed"), Bonus.MoveSpeedPercent); }
    if (Bonus.EscortShare > 0) { return FString::Printf(TEXT("+%d escort share"), Bonus.EscortShare); }
    return {};
}

inline FString ResearchHint(const FEmpirePieceState& Selection, const FEmpireBuildingView& Selected,
    const FEmpirePlayerView* Player, const FEmpireMatchSnapshot& View)
{
    const auto* Upgrade = Player ? ResearchForSelection(Selection, Player->Troop) : nullptr;
    if (!Upgrade)
    {
        return ResearchPrompt;
    }

    const auto Type = static_cast<EEmpireTechnology>(Upgrade->Type);
    const auto& Completed = Upgrade->RequiredTroop == empire::rules::UnitType::None
        ? View.CompletedTeamResearch : Player->CompletedResearch;
    const FString Label = FString::Printf(TEXT("%s (%s)"), UTF8_TO_TCHAR(Upgrade->Name), *ResearchEffect(*Upgrade));
    if (Completed.Contains(Type))
    {
        return FString::Printf(TEXT("%s: complete"), *Label);
    }
    if (const auto* Pending = View.Buildings.FindByPredicate([Type](const FEmpireBuildingView& Building)
        { return Building.Research == Type && Building.ResearchSeconds > 0; }))
    {
        return FString::Printf(TEXT("%s: researching (%ds)"), *Label, Pending->ResearchSeconds);
    }
    if (Selected.ConstructionSeconds > 0)
    {
        return FString::Printf(TEXT("%s: finish construction first"), *Label);
    }
    return FString::Printf(TEXT("U %s: %dF %dW %dG, %ds"), *Label,
        Upgrade->Cost.Food, Upgrade->Cost.Wood, Upgrade->Cost.Gold, Upgrade->Seconds);
}
}
