#pragma once

#include "Graybox/EmpireMapTypes.h"

namespace EmpireMapCatalog
{
// Built-in Stonepass plus JSON under Content/Maps, Saved/Mods/Maps, and Mods/Maps.
void Refresh();
TArray<FEmpireMapDefinition> List();
bool Find(const FString& Id, FEmpireMapDefinition& Out);
FEmpireMapDefinition Resolve(const FString& PreferredId);
FString ModsMapsDirectory();
}
