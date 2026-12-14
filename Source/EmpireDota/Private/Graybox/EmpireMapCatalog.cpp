#include "Graybox/EmpireMapCatalog.h"

#include "Graybox/GrayboxMap.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
TArray<FEmpireMapDefinition> Cached;
bool bLoaded = false;

FIntPoint ReadPoint(const TSharedPtr<FJsonObject>& Object, const TCHAR* XKey = TEXT("x"),
    const TCHAR* YKey = TEXT("y"))
{
    if (!Object.IsValid())
    {
        return FIntPoint::ZeroValue;
    }
    return FIntPoint(Object->GetIntegerField(XKey), Object->GetIntegerField(YKey));
}

FIntPoint ReadPointValue(const TSharedPtr<FJsonValue>& Value)
{
    const TSharedPtr<FJsonObject>* Object = nullptr;
    if (Value.IsValid() && Value->TryGetObject(Object) && Object && Object->IsValid())
    {
        return ReadPoint(*Object);
    }
    return FIntPoint::ZeroValue;
}

void ReadPointArray(const TSharedPtr<FJsonObject>& Root, const TCHAR* Field, TArray<FIntPoint>& Out)
{
    const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
    if (!Root->TryGetArrayField(Field, Rows) || !Rows)
    {
        return;
    }
    for (const auto& Row : *Rows)
    {
        Out.Add(ReadPointValue(Row));
    }
}

EEmpireResourceKind ParseResource(const FString& Text)
{
    if (Text.Equals(TEXT("Food"), ESearchCase::IgnoreCase)) return EEmpireResourceKind::Food;
    if (Text.Equals(TEXT("Wood"), ESearchCase::IgnoreCase)) return EEmpireResourceKind::Wood;
    if (Text.Equals(TEXT("Gold"), ESearchCase::IgnoreCase)) return EEmpireResourceKind::Gold;
    return EEmpireResourceKind::None;
}

EEmpireEnemyRole ParseEnemy(const FString& Text)
{
    if (Text.Equals(TEXT("Cavalry"), ESearchCase::IgnoreCase)) return EEmpireEnemyRole::Cavalry;
    if (Text.Equals(TEXT("Archer"), ESearchCase::IgnoreCase)) return EEmpireEnemyRole::Archer;
    return EEmpireEnemyRole::Militia;
}

void ReadScenario(const TSharedPtr<FJsonObject>& Object, FEmpireMapScenario& Out)
{
    if (!Object.IsValid())
    {
        return;
    }
    Object->TryGetNumberField(TEXT("firstRaidSecond"), Out.FirstRaidSecond);
    Object->TryGetNumberField(TEXT("warningLead"), Out.WarningLead);
    Object->TryGetNumberField(TEXT("raidInterval"), Out.RaidInterval);
    Object->TryGetNumberField(TEXT("enemyBaseHealth"), Out.EnemyBaseHealth);
    Object->TryGetNumberField(TEXT("outpostHealth"), Out.OutpostHealth);
    Object->TryGetNumberField(TEXT("outpostDamage"), Out.OutpostDamage);
    Object->TryGetNumberField(TEXT("outpostReach"), Out.OutpostReach);
}

bool ParseMapJson(const FString& JsonText, const FString& Path, bool bMod, FEmpireMapDefinition& Out)
{
    TSharedPtr<FJsonObject> Root;
    const auto Reader = TJsonReaderFactory<>::Create(JsonText);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("Empire map JSON invalid: %s"), *Path);
        return false;
    }

    Out = MakeBuiltinStonepassMap();
    Out.SourcePath = Path;
    Out.bFromMod = bMod;
    Root->TryGetStringField(TEXT("id"), Out.Id);
    Root->TryGetStringField(TEXT("displayName"), Out.DisplayName);
    Root->TryGetStringField(TEXT("author"), Out.Author);
    Root->TryGetNumberField(TEXT("halfWidth"), Out.HalfWidth);
    Root->TryGetNumberField(TEXT("halfHeight"), Out.HalfHeight);
    Root->TryGetNumberField(TEXT("cellSize"), Out.CellSize);
    Root->TryGetNumberField(TEXT("friendlyBaseHealth"), Out.FriendlyBaseHealth);

    if (const TSharedPtr<FJsonObject>* Home; Root->TryGetObjectField(TEXT("home"), Home))
    {
        Out.Home = ReadPoint(*Home);
    }
    if (const TSharedPtr<FJsonObject>* Enemy; Root->TryGetObjectField(TEXT("enemy"), Enemy))
    {
        Out.Enemy = ReadPoint(*Enemy);
    }
    if (const TSharedPtr<FJsonObject>* Outpost; Root->TryGetObjectField(TEXT("outpost"), Outpost))
    {
        Out.Outpost = ReadPoint(*Outpost);
    }
    if (const TSharedPtr<FJsonObject>* Raid; Root->TryGetObjectField(TEXT("raidApproach"), Raid))
    {
        Out.RaidApproach = ReadPoint(*Raid);
    }

    if (Root->HasField(TEXT("ridge")))
    {
        Out.RidgeCells.Reset();
        ReadPointArray(Root, TEXT("ridge"), Out.RidgeCells);
    }
    if (Root->HasField(TEXT("blocked")))
    {
        Out.ExtraBlocked.Reset();
        ReadPointArray(Root, TEXT("blocked"), Out.ExtraBlocked);
    }
    if (Root->HasField(TEXT("farmSpawns")))
    {
        Out.FarmSpawns.Reset();
        ReadPointArray(Root, TEXT("farmSpawns"), Out.FarmSpawns);
    }
    if (Root->HasField(TEXT("plots")))
    {
        Out.Plots.Reset();
        ReadPointArray(Root, TEXT("plots"), Out.Plots);
    }

    if (const TArray<TSharedPtr<FJsonValue>>* Rows; Root->TryGetArrayField(TEXT("resources"), Rows) && Rows)
    {
        Out.Resources.Reset();
        for (const auto& Row : *Rows)
        {
            const TSharedPtr<FJsonObject>* Object = nullptr;
            if (!Row->TryGetObject(Object) || !Object || !Object->IsValid())
            {
                continue;
            }
            FEmpireMapResource Site;
            Site.Cell = ReadPoint(*Object);
            FString Type;
            (*Object)->TryGetStringField(TEXT("type"), Type);
            Site.Type = ParseResource(Type);
            (*Object)->TryGetNumberField(TEXT("quantity"), Site.Quantity);
            Site.FiveSeatCell = Site.Cell;
            Site.FiveSeatQuantity = Site.Quantity;
            if ((*Object)->HasField(TEXT("fiveSeat")))
            {
                if (const TSharedPtr<FJsonObject>* Five; (*Object)->TryGetObjectField(TEXT("fiveSeat"), Five))
                {
                    Site.FiveSeatCell = ReadPoint(*Five);
                    (*Five)->TryGetNumberField(TEXT("quantity"), Site.FiveSeatQuantity);
                }
            }
            else
            {
                (*Object)->TryGetNumberField(TEXT("fiveSeatQuantity"), Site.FiveSeatQuantity);
                if ((*Object)->HasField(TEXT("fiveSeatX")))
                {
                    Site.FiveSeatCell = FIntPoint((*Object)->GetIntegerField(TEXT("fiveSeatX")),
                        (*Object)->GetIntegerField(TEXT("fiveSeatY")));
                }
            }
            if (Site.Type != EEmpireResourceKind::None)
            {
                Out.Resources.Add(Site);
            }
        }
    }

    auto ReadGarrison = [](const TSharedPtr<FJsonObject>& RootObject, const TCHAR* Field,
        TArray<FEmpireMapGarrison>& Dest)
    {
        const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
        if (!RootObject->TryGetArrayField(Field, Rows) || !Rows)
        {
            return;
        }
        for (const auto& Row : *Rows)
        {
            const TSharedPtr<FJsonObject>* Object = nullptr;
            if (!Row->TryGetObject(Object) || !Object || !Object->IsValid())
            {
                continue;
            }
            FEmpireMapGarrison Entry;
            Entry.Cell = ReadPoint(*Object);
            FString Role;
            (*Object)->TryGetStringField(TEXT("role"), Role);
            Entry.Role = ParseEnemy(Role);
            Dest.Add(Entry);
        }
    };
    if (Root->HasField(TEXT("garrison")))
    {
        Out.Garrison.Reset();
        ReadGarrison(Root, TEXT("garrison"), Out.Garrison);
    }
    if (Root->HasField(TEXT("garrisonFiveSeat")))
    {
        Out.GarrisonFiveSeat.Reset();
        ReadGarrison(Root, TEXT("garrisonFiveSeat"), Out.GarrisonFiveSeat);
    }

    if (const TSharedPtr<FJsonObject>* Scenario; Root->TryGetObjectField(TEXT("scenario"), Scenario))
    {
        if (const TSharedPtr<FJsonObject>* Rapid; (*Scenario)->TryGetObjectField(TEXT("rapid"), Rapid))
        {
            ReadScenario(*Rapid, Out.Rapid);
        }
        if (const TSharedPtr<FJsonObject>* Five; (*Scenario)->TryGetObjectField(TEXT("fiveSeat"), Five))
        {
            ReadScenario(*Five, Out.FiveSeat);
        }
    }

    if (Out.Id.IsEmpty() || Out.FarmSpawns.Num() == 0 || Out.Plots.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("Empire map missing id/farmSpawns/plots: %s"), *Path);
        return false;
    }
    // V1 pathing still uses GrayboxMap half-size; reject mismatched boards.
    if (Out.HalfWidth != EmpireGraybox::HalfWidth || Out.HalfHeight != EmpireGraybox::HalfHeight)
    {
        UE_LOG(LogTemp, Warning, TEXT("Empire map grid must be %dx%d cells (half %d/%d): %s"),
            EmpireGraybox::HalfWidth * 2 + 1, EmpireGraybox::HalfHeight * 2 + 1,
            EmpireGraybox::HalfWidth, EmpireGraybox::HalfHeight, *Path);
        return false;
    }
    return true;
}

void LoadDirectory(const FString& Directory, bool bMod)
{
    if (!FPaths::DirectoryExists(Directory))
    {
        return;
    }
    TArray<FString> Files;
    IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.json")), true, false);
    for (const FString& File : Files)
    {
        if (File.StartsWith(TEXT("_")))
        {
            continue; // templates / drafts
        }
        const FString Path = Directory / File;
        FString Json;
        if (!FFileHelper::LoadFileToString(Json, *Path))
        {
            continue;
        }
        FEmpireMapDefinition Map;
        if (!ParseMapJson(Json, Path, bMod, Map))
        {
            continue;
        }
        const int32 Existing = Cached.IndexOfByPredicate([&](const FEmpireMapDefinition& Entry)
            { return Entry.Id.Equals(Map.Id, ESearchCase::IgnoreCase); });
        if (Existing != INDEX_NONE)
        {
            // Later directories (mods) override earlier ones with the same id.
            Cached[Existing] = Map;
        }
        else
        {
            Cached.Add(MoveTemp(Map));
        }
    }
}

void EnsureModFolders()
{
    IFileManager::Get().MakeDirectory(*EmpireMapCatalog::ModsMapsDirectory(), true);
    IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir() / TEXT("Mods/Maps")), true);
}
}

FEmpireMapDefinition MakeBuiltinStonepassMap()
{
    using namespace EmpireGraybox;
    FEmpireMapDefinition Map;
    Map.Id = TEXT("stonepass");
    Map.DisplayName = TEXT("Stonepass");
    Map.Author = TEXT("Empire Dota");
    Map.HalfWidth = HalfWidth;
    Map.HalfHeight = HalfHeight;
    Map.CellSize = CellSize;
    Map.Home = Home;
    Map.Enemy = Enemy;
    Map.Outpost = Outpost;
    Map.RaidApproach = RaidApproach;
    Map.FriendlyBaseHealth = 300;
    for (int32 Y = -HalfHeight; Y <= HalfHeight; ++Y)
    {
        const FIntPoint Cell(0, Y);
        if (IsRidge(Cell))
        {
            Map.RidgeCells.Add(Cell);
        }
    }
    for (const FIntPoint Spawn : FarmSpawns)
    {
        Map.FarmSpawns.Add(Spawn);
    }
    for (const FIntPoint Plot : Plots)
    {
        Map.Plots.Add(Plot);
    }
    for (const FResourceSite& Site : Resources)
    {
        FEmpireMapResource Row;
        Row.Cell = Site.Cell;
        Row.Type = Site.Type;
        Row.Quantity = Site.Quantity;
        Row.FiveSeatCell = Site.FiveSeatCell;
        Row.FiveSeatQuantity = Site.FiveSeatQuantity;
        Map.Resources.Add(Row);
    }
    Map.Garrison.Add({FIntPoint(8, 1), EEmpireEnemyRole::Militia});
    Map.GarrisonFiveSeat = {
        {FIntPoint(8, 1), EEmpireEnemyRole::Militia},
        {FIntPoint(5, 1), EEmpireEnemyRole::Militia},
        {FIntPoint(6, 1), EEmpireEnemyRole::Archer},
        {FIntPoint(10, 2), EEmpireEnemyRole::Archer},
    };
    Map.Rapid = {RapidScenario.FirstRaidSecond, RapidScenario.WarningLead, RapidScenario.RaidInterval,
        RapidScenario.EnemyBaseHealth, RapidScenario.OutpostHealth, RapidScenario.OutpostDamage,
        RapidScenario.OutpostReach};
    Map.FiveSeat = {FiveSeatScenario.FirstRaidSecond, FiveSeatScenario.WarningLead,
        FiveSeatScenario.RaidInterval, FiveSeatScenario.EnemyBaseHealth, FiveSeatScenario.OutpostHealth,
        FiveSeatScenario.OutpostDamage, FiveSeatScenario.OutpostReach};
    return Map;
}

namespace EmpireMapCatalog
{
FString ModsMapsDirectory()
{
    return FPaths::ProjectDir() / TEXT("Mods/Maps");
}

void Refresh()
{
    Cached.Reset();
    Cached.Add(MakeBuiltinStonepassMap());
    EnsureModFolders();
    LoadDirectory(FPaths::ProjectContentDir() / TEXT("Maps"), false);
    LoadDirectory(FPaths::ProjectSavedDir() / TEXT("Mods/Maps"), true);
    LoadDirectory(ModsMapsDirectory(), true);
    bLoaded = true;
    UE_LOG(LogTemp, Display, TEXT("Empire maps loaded: %d (mods dir %s)"), Cached.Num(),
        *ModsMapsDirectory());
}

TArray<FEmpireMapDefinition> List()
{
    if (!bLoaded)
    {
        Refresh();
    }
    return Cached;
}

bool Find(const FString& Id, FEmpireMapDefinition& Out)
{
    if (!bLoaded)
    {
        Refresh();
    }
    if (const auto* Found = Cached.FindByPredicate([&](const FEmpireMapDefinition& Entry)
        { return Entry.Id.Equals(Id, ESearchCase::IgnoreCase); }))
    {
        Out = *Found;
        return true;
    }
    return false;
}

FEmpireMapDefinition Resolve(const FString& PreferredId)
{
    FEmpireMapDefinition Map;
    if (!PreferredId.IsEmpty() && Find(PreferredId, Map))
    {
        return Map;
    }
    if (!bLoaded)
    {
        Refresh();
    }
    return Cached.Num() > 0 ? Cached[0] : MakeBuiltinStonepassMap();
}
}
