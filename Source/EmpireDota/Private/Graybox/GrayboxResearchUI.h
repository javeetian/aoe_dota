#pragma once

#include "Containers/StringConv.h"
#include "Graybox/EmpireGrayboxTypes.h"
#include "Rules/RulesCatalog.h"

namespace EmpireGraybox
{
using empire::rules::catalog::TechnologyDefinition;

inline constexpr const TCHAR* ResearchPrompt = TEXT("U research at Main Base / your seat's facility");

inline const TechnologyDefinition* ResearchForSelection(const FEmpirePieceState& State,
    EEmpireFacility Seat, int Index = 0)
{
    using namespace empire::rules;
    if (State.RuleId <= 0 || State.Health <= 0)
    {
        return nullptr;
    }

    Facility Building = Facility::None;
    switch (State.Kind)
    {
    case EEmpirePieceKind::FriendlyBase: Building = Facility::MainBase; break;
    case EEmpirePieceKind::Facility: Building = static_cast<Facility>(State.Facility); break;
    default: return nullptr;
    }
    return catalog::ResearchForSeat(Building, static_cast<Facility>(Seat), Index);
}

inline int ResearchCountForSelection(const FEmpirePieceState& State, EEmpireFacility Seat)
{
    using namespace empire::rules;
    if (State.RuleId <= 0 || State.Health <= 0)
    {
        return 0;
    }

    switch (State.Kind)
    {
    case EEmpirePieceKind::FriendlyBase:
        return catalog::ResearchCount(Facility::MainBase, static_cast<Facility>(Seat));
    case EEmpirePieceKind::Facility:
        return catalog::ResearchCount(static_cast<Facility>(State.Facility), static_cast<Facility>(Seat));
    default:
        return 0;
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
    if (!Player)
    {
        return ResearchPrompt;
    }
    const int Count = ResearchCountForSelection(Selection, Player->Seat);
    if (Count == 0)
    {
        return ResearchPrompt;
    }

    TArray<FString> Options;
    for (int Index = 0; Index < Count; ++Index)
    {
        const auto* Upgrade = ResearchForSelection(Selection, Player->Seat, Index);
        if (!Upgrade)
        {
            continue;
        }
        const auto Type = static_cast<EEmpireTechnology>(Upgrade->Type);
        const auto& Completed = Upgrade->RequiredTroop == empire::rules::UnitType::None
            ? View.CompletedTeamResearch : Player->CompletedResearch;
        const FString Label = FString::Printf(TEXT("%s (%s)"), UTF8_TO_TCHAR(Upgrade->Name), *ResearchEffect(*Upgrade));
        if (Completed.Contains(Type))
        {
            Options.Add(FString::Printf(TEXT("%s: complete"), *Label));
        }
        else if (const auto* Pending = View.Buildings.FindByPredicate([Type](const FEmpireBuildingView& Building)
            { return Building.Research == Type && Building.ResearchSeconds > 0; }))
        {
            Options.Add(FString::Printf(TEXT("%s: researching (%ds)"), *Label, Pending->ResearchSeconds));
        }
        else if (Selected.ConstructionSeconds > 0)
        {
            Options.Add(FString::Printf(TEXT("%s: finish construction first"), *Label));
        }
        else
        {
            const TCHAR* Key = Index == 0 ? TEXT("U") : TEXT("I");
            Options.Add(FString::Printf(TEXT("%s %s: %dF %dW %dG, %ds"), Key, *Label,
                Upgrade->Cost.Food, Upgrade->Cost.Wood, Upgrade->Cost.Gold, Upgrade->Seconds));
        }
    }
    return Options.IsEmpty() ? FString(ResearchPrompt) : FString::Join(Options, TEXT("   "));
}
}
