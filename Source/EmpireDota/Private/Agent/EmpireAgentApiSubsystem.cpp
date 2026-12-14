#include "Agent/EmpireAgentApiSubsystem.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "EmpireGameState.h"
#include "EmpireMatchTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/EmpireGrayboxPiece.h"
#include "Graybox/GrayboxMap.h"
#include "HttpPath.h"
#include "HttpServerModule.h"
#include "HttpServerRequest.h"
#include "HttpServerResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Room/EmpireRoomSubsystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogEmpireAgentApi, Log, All);

namespace
{
using FJsonWriterRef = TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>>;

template <typename Enum>
FString EnumName(Enum Value)
{
    if (const UEnum* Meta = StaticEnum<Enum>())
    {
        return Meta->GetNameStringByValue(static_cast<int64>(Value));
    }
    return TEXT("None");
}

template <typename Enum>
bool ParseEnum(const FString& Text, Enum& Out)
{
    if (Text.IsEmpty())
    {
        return false;
    }
    if (const UEnum* Meta = StaticEnum<Enum>())
    {
        const int64 Value = Meta->GetValueByNameString(Text, EGetByNameFlags::None);
        if (Value != INDEX_NONE)
        {
            Out = static_cast<Enum>(Value);
            return true;
        }
        for (int32 Index = 0; Index < Meta->NumEnums() - 1; ++Index)
        {
            if (Meta->GetNameStringByIndex(Index).Equals(Text, ESearchCase::IgnoreCase) ||
                Meta->GetDisplayNameTextByIndex(Index).ToString().Equals(Text, ESearchCase::IgnoreCase))
            {
                Out = static_cast<Enum>(Meta->GetValueByIndex(Index));
                return true;
            }
        }
    }
    return false;
}

FString BodyText(const FHttpServerRequest& Request)
{
    if (Request.Body.Num() == 0)
    {
        return FString();
    }
    TArray<uint8> Bytes = Request.Body;
    Bytes.Add(0);
    return FString(UTF8_TO_TCHAR(reinterpret_cast<const char*>(Bytes.GetData())));
}

TSharedPtr<FJsonObject> ParseBody(const FHttpServerRequest& Request, FString& Error)
{
    const FString Text = BodyText(Request);
    if (Text.IsEmpty())
    {
        return MakeShared<FJsonObject>();
    }
    TSharedPtr<FJsonObject> Object;
    const auto Reader = TJsonReaderFactory<>::Create(Text);
    if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid())
    {
        Error = TEXT("Request body must be a JSON object.");
        return nullptr;
    }
    return Object;
}

TUniquePtr<FHttpServerResponse> JsonResponse(EHttpServerResponseCodes Code, const TSharedRef<FJsonObject>& Object)
{
    FString Text;
    const FJsonWriterRef Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
    FJsonSerializer::Serialize(Object, Writer);
    auto Response = FHttpServerResponse::Create(Text, TEXT("application/json"));
    Response->Code = Code;
    Response->Headers.Add(TEXT("Access-Control-Allow-Origin"), {TEXT("*")});
    Response->Headers.Add(TEXT("Cache-Control"), {TEXT("no-store")});
    return Response;
}

TUniquePtr<FHttpServerResponse> ErrorResponse(EHttpServerResponseCodes Code, const FString& Message)
{
    const auto Object = MakeShared<FJsonObject>();
    Object->SetBoolField(TEXT("ok"), false);
    Object->SetStringField(TEXT("error"), Message);
    return JsonResponse(Code, Object);
}

TSharedRef<FJsonObject> ResourcesJson(const FEmpireResources& Resources)
{
    const auto Object = MakeShared<FJsonObject>();
    Object->SetNumberField(TEXT("food"), Resources.Food);
    Object->SetNumberField(TEXT("wood"), Resources.Wood);
    Object->SetNumberField(TEXT("gold"), Resources.Gold);
    return Object;
}

TSharedRef<FJsonObject> CellJson(FIntPoint Cell)
{
    const auto Object = MakeShared<FJsonObject>();
    Object->SetNumberField(TEXT("x"), Cell.X);
    Object->SetNumberField(TEXT("y"), Cell.Y);
    return Object;
}

bool ReadCell(const TSharedPtr<FJsonObject>& Object, FIntPoint& Cell)
{
    if (!Object.IsValid())
    {
        return false;
    }
    if (Object->HasTypedField<EJson::Object>(TEXT("cell")))
    {
        const auto Nested = Object->GetObjectField(TEXT("cell"));
        if (!Nested.IsValid() || !Nested->HasField(TEXT("x")) || !Nested->HasField(TEXT("y")))
        {
            return false;
        }
        Cell = FIntPoint(Nested->GetIntegerField(TEXT("x")), Nested->GetIntegerField(TEXT("y")));
        return true;
    }
    if (Object->HasTypedField<EJson::Array>(TEXT("cell")))
    {
        const auto Values = Object->GetArrayField(TEXT("cell"));
        if (Values.Num() != 2 || !Values[0].IsValid() || !Values[1].IsValid())
        {
            return false;
        }
        Cell = FIntPoint(static_cast<int32>(Values[0]->AsNumber()), static_cast<int32>(Values[1]->AsNumber()));
        return true;
    }
    return false;
}

FString HeaderValue(const FHttpServerRequest& Request, const TCHAR* Name)
{
    if (const auto* Values = Request.Headers.Find(Name))
    {
        return Values->Num() > 0 ? (*Values)[0] : FString();
    }
    // Some clients normalize header names differently.
    for (const auto& Pair : Request.Headers)
    {
        if (Pair.Key.Equals(Name, ESearchCase::IgnoreCase) && Pair.Value.Num() > 0)
        {
            return Pair.Value[0];
        }
    }
    return FString();
}
}

bool UEmpireAgentApiSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    int32 Requested = 0;
    return Super::ShouldCreateSubsystem(Outer) &&
        FParse::Value(FCommandLine::Get(), TEXT("EmpireApiPort="), Requested) &&
        Requested > 0 && Requested <= 65535;
}

void UEmpireAgentApiSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    FParse::Value(FCommandLine::Get(), TEXT("EmpireApiPort="), Port);
    FParse::Value(FCommandLine::Get(), TEXT("EmpireApiToken="), Token);
    BindRoutes();
}

void UEmpireAgentApiSubsystem::Deinitialize()
{
    UnbindRoutes();
    Super::Deinitialize();
}

void UEmpireAgentApiSubsystem::BindRoutes()
{
    FHttpServerModule& Module = FModuleManager::LoadModuleChecked<FHttpServerModule>(TEXT("HTTPServer"));
    Router = Module.GetHttpRouter(static_cast<uint32>(Port), true);
    if (!Router.IsValid())
    {
        UE_LOG(LogEmpireAgentApi, Error, TEXT("Failed to bind Empire Agent API on port %d"), Port);
        return;
    }

    auto Bind = [this](const TCHAR* Path, EHttpServerRequestVerbs Verb, auto Handler)
    {
        const FHttpRouteHandle Handle = Router->BindRoute(FHttpPath(Path), Verb,
            FHttpRequestHandler::CreateUObject(this, Handler));
        if (Handle.IsValid())
        {
            Routes.Add(Handle);
        }
    };

    Bind(TEXT("/v1/health"), EHttpServerRequestVerbs::VERB_GET, &UEmpireAgentApiSubsystem::HandleHealth);
    Bind(TEXT("/v1/state"), EHttpServerRequestVerbs::VERB_GET, &UEmpireAgentApiSubsystem::HandleState);
    Bind(TEXT("/v1/command"), EHttpServerRequestVerbs::VERB_POST, &UEmpireAgentApiSubsystem::HandleCommand);
    Bind(TEXT("/v1/order"), EHttpServerRequestVerbs::VERB_POST, &UEmpireAgentApiSubsystem::HandleOrder);
    Bind(TEXT("/v1/rally"), EHttpServerRequestVerbs::VERB_POST, &UEmpireAgentApiSubsystem::HandleRally);
    Bind(TEXT("/v1/session"), EHttpServerRequestVerbs::VERB_POST, &UEmpireAgentApiSubsystem::HandleSession);
    Module.StartAllListeners();
    UE_LOG(LogEmpireAgentApi, Display, TEXT("Empire Agent API listening on http://127.0.0.1:%d/v1"), Port);
}

void UEmpireAgentApiSubsystem::UnbindRoutes()
{
    if (Router.IsValid())
    {
        for (const FHttpRouteHandle& Handle : Routes)
        {
            Router->UnbindRoute(Handle);
        }
    }
    Routes.Reset();
    Router.Reset();
    if (FHttpServerModule::IsAvailable())
    {
        FHttpServerModule::Get().StopAllListeners();
    }
}

bool UEmpireAgentApiSubsystem::Authorize(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete) const
{
    if (Token.IsEmpty())
    {
        return true;
    }
    const FString Bearer = HeaderValue(Request, TEXT("Authorization"));
    const FString Direct = HeaderValue(Request, TEXT("X-Empire-Api-Token"));
    const bool bOk = Direct.Equals(Token) || Bearer.Equals(FString::Printf(TEXT("Bearer %s"), *Token));
    if (!bOk)
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::Denied, TEXT("Invalid API token.")));
    }
    return bOk;
}

AEmpireGrayboxController* UEmpireAgentApiSubsystem::LocalController() const
{
    auto* World = GetGameInstance()->GetWorld();
    return World ? Cast<AEmpireGrayboxController>(World->GetFirstPlayerController()) : nullptr;
}

AEmpireGrayboxPiece* UEmpireAgentApiSubsystem::FindPiece(UWorld& World, int32 RuleId, bool bHaveCell, FIntPoint Cell) const
{
    AEmpireGrayboxPiece* ByCell = nullptr;
    for (TActorIterator<AEmpireGrayboxPiece> It(&World); It; ++It)
    {
        const auto& Piece = It->GetPiece();
        if (RuleId > 0 && Piece.RuleId == RuleId)
        {
            return *It;
        }
        if (bHaveCell && EmpireGraybox::ToCell(It->GetActorLocation()) == Cell)
        {
            ByCell = *It;
        }
    }
    return RuleId > 0 ? nullptr : ByCell;
}

bool UEmpireAgentApiSubsystem::HandleHealth(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
    if (!Authorize(Request, OnComplete))
    {
        return true;
    }
    const auto* Player = LocalController();
    const auto Object = MakeShared<FJsonObject>();
    Object->SetBoolField(TEXT("ok"), true);
    Object->SetNumberField(TEXT("port"), Port);
    Object->SetBoolField(TEXT("hasToken"), !Token.IsEmpty());
    Object->SetNumberField(TEXT("playerId"), Player ? Player->GetMatchPlayerId() : 0);
    OnComplete(JsonResponse(EHttpServerResponseCodes::Ok, Object));
    return true;
}

bool UEmpireAgentApiSubsystem::HandleState(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
    if (!Authorize(Request, OnComplete))
    {
        return true;
    }

    auto* World = GetGameInstance()->GetWorld();
    const auto* Player = LocalController();
    const auto* State = World ? World->GetGameState<AEmpireGameState>() : nullptr;
    const auto Object = MakeShared<FJsonObject>();
    Object->SetBoolField(TEXT("ok"), true);
    Object->SetNumberField(TEXT("playerId"), Player ? Player->GetMatchPlayerId() : 0);
    if (auto* Room = GetGameInstance()->GetSubsystem<UEmpireRoomSubsystem>())
    {
        Object->SetStringField(TEXT("roomStatus"), Room->GetStatus());
    }

    if (!State)
    {
        Object->SetStringField(TEXT("phase"), TEXT("None"));
        OnComplete(JsonResponse(EHttpServerResponseCodes::Ok, Object));
        return true;
    }

    const FEmpireMatchSnapshot& View = State->Snapshot;
    Object->SetStringField(TEXT("phase"), EnumName(View.Phase));
    Object->SetNumberField(TEXT("round"), View.RoundNumber);
    Object->SetBoolField(TEXT("frontMenu"), View.bFrontMenu);
    Object->SetNumberField(TEXT("requiredPlayers"), View.RequiredPlayers);
    Object->SetNumberField(TEXT("elapsedSeconds"), View.ElapsedSeconds);
    Object->SetObjectField(TEXT("available"), ResourcesJson(View.Available));
    Object->SetObjectField(TEXT("starterReserve"), ResourcesJson(View.StarterReserve));
    Object->SetNumberField(TEXT("farmerCarryCapacity"), View.FarmerCarryCapacity);

    TArray<TSharedPtr<FJsonValue>> Research;
    for (const auto Tech : View.CompletedTeamResearch)
    {
        Research.Add(MakeShared<FJsonValueString>(EnumName(Tech)));
    }
    Object->SetArrayField(TEXT("completedTeamResearch"), Research);

    TArray<TSharedPtr<FJsonValue>> Players;
    for (const auto& Entry : View.Players)
    {
        const auto Row = MakeShared<FJsonObject>();
        Row->SetNumberField(TEXT("playerId"), Entry.PlayerId);
        Row->SetStringField(TEXT("seat"), EnumName(Entry.Seat));
        Row->SetStringField(TEXT("nation"), EnumName(Entry.Nation));
        Row->SetBoolField(TEXT("ready"), Entry.bReady);
        Row->SetBoolField(TEXT("connected"), Entry.bConnected);
        Row->SetBoolField(TEXT("starterBuildingSpent"), Entry.bStarterBuildingSpent);
        Row->SetBoolField(TEXT("starterTroopSpent"), Entry.bStarterTroopSpent);
        Row->SetNumberField(TEXT("farmerId"), Entry.FarmerId);
        Row->SetNumberField(TEXT("farmerRespawnSeconds"), Entry.FarmerRespawnSeconds);
        Row->SetNumberField(TEXT("populationUsed"), Entry.PopulationUsed);
        TArray<TSharedPtr<FJsonValue>> Done;
        for (const auto Tech : Entry.CompletedResearch)
        {
            Done.Add(MakeShared<FJsonValueString>(EnumName(Tech)));
        }
        Row->SetArrayField(TEXT("completedResearch"), Done);
        if (Player && Entry.PlayerId == Player->GetMatchPlayerId())
        {
            Object->SetObjectField(TEXT("me"), Row);
        }
        Players.Add(MakeShared<FJsonValueObject>(Row));
    }
    Object->SetArrayField(TEXT("players"), Players);

    TArray<TSharedPtr<FJsonValue>> Buildings;
    for (const auto& Building : View.Buildings)
    {
        const auto Row = MakeShared<FJsonObject>();
        Row->SetNumberField(TEXT("buildingId"), Building.BuildingId);
        Row->SetStringField(TEXT("type"), EnumName(Building.Type));
        Row->SetNumberField(TEXT("builderId"), Building.BuilderId);
        Row->SetNumberField(TEXT("constructionSeconds"), Building.ConstructionSeconds);
        Row->SetStringField(TEXT("research"), EnumName(Building.Research));
        Row->SetNumberField(TEXT("researchSeconds"), Building.ResearchSeconds);
        TArray<TSharedPtr<FJsonValue>> Jobs;
        for (const auto& Job : Building.TrainingJobs)
        {
            const auto JobRow = MakeShared<FJsonObject>();
            JobRow->SetStringField(TEXT("troop"), EnumName(Job.Troop));
            JobRow->SetNumberField(TEXT("seconds"), Job.Seconds);
            Jobs.Add(MakeShared<FJsonValueObject>(JobRow));
        }
        Row->SetArrayField(TEXT("trainingJobs"), Jobs);
        Buildings.Add(MakeShared<FJsonValueObject>(Row));
    }
    Object->SetArrayField(TEXT("buildings"), Buildings);

    TArray<TSharedPtr<FJsonValue>> Units;
    for (const auto& Unit : View.Units)
    {
        const auto Row = MakeShared<FJsonObject>();
        Row->SetNumberField(TEXT("unitId"), Unit.UnitId);
        Row->SetNumberField(TEXT("ownerId"), Unit.OwnerId);
        Row->SetStringField(TEXT("type"), EnumName(Unit.Type));
        Row->SetNumberField(TEXT("armorBonus"), Unit.ArmorBonus);
        Row->SetNumberField(TEXT("spawnBuildingId"), Unit.SpawnBuildingId);
        Units.Add(MakeShared<FJsonValueObject>(Row));
    }
    Object->SetArrayField(TEXT("units"), Units);

    TArray<TSharedPtr<FJsonValue>> Pieces;
    for (TActorIterator<AEmpireGrayboxPiece> It(World); It; ++It)
    {
        const auto& Piece = It->GetPiece();
        const FIntPoint Cell = EmpireGraybox::ToCell(It->GetActorLocation());
        const auto Row = MakeShared<FJsonObject>();
        Row->SetNumberField(TEXT("id"), Piece.RuleId);
        Row->SetStringField(TEXT("kind"), EnumName(Piece.Kind));
        Row->SetStringField(TEXT("unit"), EnumName(Piece.Unit));
        Row->SetStringField(TEXT("facility"), EnumName(Piece.Facility));
        Row->SetStringField(TEXT("resource"), EnumName(Piece.Resource));
        Row->SetStringField(TEXT("enemyRole"), EnumName(Piece.EnemyRole));
        Row->SetNumberField(TEXT("playerId"), Piece.PlayerId);
        Row->SetNumberField(TEXT("health"), Piece.Health);
        Row->SetNumberField(TEXT("maxHealth"), Piece.MaxHealth);
        Row->SetNumberField(TEXT("resourceLeft"), Piece.ResourceLeft);
        Row->SetStringField(TEXT("carriedResource"), EnumName(Piece.CarriedResource));
        Row->SetNumberField(TEXT("carriedAmount"), Piece.CarriedAmount);
        Row->SetBoolField(TEXT("constructing"), Piece.bConstructing);
        Row->SetNumberField(TEXT("escortTargetId"), Piece.EscortTargetId);
        Row->SetStringField(TEXT("farmerAction"), EnumName(Piece.FarmerAction));
        Row->SetObjectField(TEXT("cell"), CellJson(Cell));
        Pieces.Add(MakeShared<FJsonValueObject>(Row));
    }
    Object->SetArrayField(TEXT("pieces"), Pieces);

    TArray<TSharedPtr<FJsonValue>> Signals;
    for (const auto& Signal : State->GetTeamSignals())
    {
        if (!Signal.IsActive(View.ElapsedSeconds))
        {
            continue;
        }
        const auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("kind"), EnumName(Signal.Kind));
        Row->SetNumberField(TEXT("senderId"), Signal.SenderId);
        Row->SetObjectField(TEXT("cell"), CellJson(EmpireGraybox::ToCell(Signal.Location)));
        Row->SetNumberField(TEXT("publishedSecond"), Signal.PublishedSecond);
        Row->SetNumberField(TEXT("expiresAtSecond"), Signal.ExpiresAtSecond);
        Signals.Add(MakeShared<FJsonValueObject>(Row));
    }
    Object->SetArrayField(TEXT("signals"), Signals);

    OnComplete(JsonResponse(EHttpServerResponseCodes::Ok, Object));
    return true;
}

bool UEmpireAgentApiSubsystem::HandleCommand(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
    if (!Authorize(Request, OnComplete))
    {
        return true;
    }
    auto* Player = LocalController();
    if (!Player)
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::Conflict, TEXT("No local player controller.")));
        return true;
    }

    FString ParseError;
    const auto Body = ParseBody(Request, ParseError);
    if (!Body.IsValid())
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest, ParseError));
        return true;
    }

    FEmpireCommand Command;
    FString KindText;
    if (!Body->TryGetStringField(TEXT("kind"), KindText) || !ParseEnum(KindText, Command.Kind) ||
        Command.Kind == EEmpireCommandKind::None)
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest,
            TEXT("kind must be ChooseLoadout, ChooseNation, SetReady, Train, or Research.")));
        return true;
    }

    if (FString Seat; Body->TryGetStringField(TEXT("seat"), Seat))
    {
        ParseEnum(Seat, Command.Seat);
    }
    if (FString Nation; Body->TryGetStringField(TEXT("nation"), Nation))
    {
        ParseEnum(Nation, Command.Nation);
    }
    if (FString Troop; Body->TryGetStringField(TEXT("troop"), Troop))
    {
        ParseEnum(Troop, Command.Troop);
    }
    if (FString Upgrade; Body->TryGetStringField(TEXT("upgrade"), Upgrade) ||
        Body->TryGetStringField(TEXT("technology"), Upgrade))
    {
        ParseEnum(Upgrade, Command.Upgrade);
    }
    if (Body->HasField(TEXT("buildingId")))
    {
        Command.BuildingId = Body->GetIntegerField(TEXT("buildingId"));
    }
    if (Body->HasField(TEXT("ready")))
    {
        Command.bReady = Body->GetBoolField(TEXT("ready"));
    }

    bCapturedCommand = false;
    CapturedCommandResult = EEmpireCommandResult::InvalidCommand;
    Player->OnCommandResolved.AddDynamic(this, &UEmpireAgentApiSubsystem::CaptureCommandResult);
    Player->ServerSubmitCommand(Command);
    Player->OnCommandResolved.RemoveDynamic(this, &UEmpireAgentApiSubsystem::CaptureCommandResult);

    const auto Object = MakeShared<FJsonObject>();
    Object->SetBoolField(TEXT("ok"), bCapturedCommand ? CapturedCommandResult == EEmpireCommandResult::Accepted : true);
    Object->SetBoolField(TEXT("queued"), !bCapturedCommand);
    Object->SetStringField(TEXT("kind"), EnumName(Command.Kind));
    Object->SetStringField(TEXT("result"), bCapturedCommand ? EnumName(CapturedCommandResult) : TEXT("Queued"));
    OnComplete(JsonResponse(EHttpServerResponseCodes::Ok, Object));
    return true;
}

void UEmpireAgentApiSubsystem::CaptureCommandResult(EEmpireCommandKind, EEmpireCommandResult Result)
{
    CapturedCommandResult = Result;
    bCapturedCommand = true;
}

bool UEmpireAgentApiSubsystem::HandleOrder(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
    if (!Authorize(Request, OnComplete))
    {
        return true;
    }
    auto* Player = LocalController();
    auto* World = GetGameInstance()->GetWorld();
    if (!Player || !World)
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::Conflict, TEXT("No local match world.")));
        return true;
    }

    FString ParseError;
    const auto Body = ParseBody(Request, ParseError);
    if (!Body.IsValid())
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest, ParseError));
        return true;
    }

    FEmpireWorldOrder Order;
    FString ActionText;
    if (!Body->TryGetStringField(TEXT("action"), ActionText) || !ParseEnum(ActionText, Order.Action) ||
        Order.Action == EEmpireWorldAction::None)
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest,
            TEXT("action must be Move, Gather, Deliver, Construct, Attack, or Escort.")));
        return true;
    }

    if (!Body->HasTypedField<EJson::Array>(TEXT("unitIds")))
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest, TEXT("unitIds array is required.")));
        return true;
    }
    for (const auto& Value : Body->GetArrayField(TEXT("unitIds")))
    {
        if (Value.IsValid())
        {
            Order.UnitIds.Add(static_cast<int32>(Value->AsNumber()));
        }
    }
    if (Order.UnitIds.IsEmpty())
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest, TEXT("unitIds must not be empty.")));
        return true;
    }

    FIntPoint Cell = FIntPoint::ZeroValue;
    const bool bHaveCell = ReadCell(Body, Cell);
    if (bHaveCell)
    {
        Order.Destination = Cell;
    }
    if (FString Facility; Body->TryGetStringField(TEXT("facility"), Facility))
    {
        ParseEnum(Facility, Order.Facility);
    }

    const int32 TargetId = Body->HasField(TEXT("targetId")) ? Body->GetIntegerField(TEXT("targetId")) : 0;
    if (Order.Action != EEmpireWorldAction::Move)
    {
        Order.Target = FindPiece(*World, TargetId, bHaveCell, Cell);
        if (!Order.Target)
        {
            OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest,
                TEXT("Provide targetId or cell for a valid world target.")));
            return true;
        }
    }
    else if (!bHaveCell)
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest, TEXT("Move requires cell.")));
        return true;
    }

    EEmpireCommandResult Result = EEmpireCommandResult::InvalidCommand;
    bool bResolved = false;
    const FDelegateHandle Handle = Player->OnWorldOrderResolved().AddLambda(
        [&Result, &bResolved](EEmpireWorldAction, EEmpireCommandResult Resolved)
        {
            Result = Resolved;
            bResolved = true;
        });
    Player->ServerIssueWorldOrder(Order);
    Player->OnWorldOrderResolved().Remove(Handle);

    const auto Object = MakeShared<FJsonObject>();
    Object->SetBoolField(TEXT("ok"), bResolved ? Result == EEmpireCommandResult::Accepted : true);
    Object->SetBoolField(TEXT("queued"), !bResolved);
    Object->SetStringField(TEXT("action"), EnumName(Order.Action));
    Object->SetStringField(TEXT("result"), bResolved ? EnumName(Result) : TEXT("Queued"));
    OnComplete(JsonResponse(EHttpServerResponseCodes::Ok, Object));
    return true;
}

bool UEmpireAgentApiSubsystem::HandleRally(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
    if (!Authorize(Request, OnComplete))
    {
        return true;
    }
    auto* Player = LocalController();
    if (!Player)
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::Conflict, TEXT("No local player controller.")));
        return true;
    }

    FString ParseError;
    const auto Body = ParseBody(Request, ParseError);
    FIntPoint Cell;
    if (!Body.IsValid() || !ReadCell(Body, Cell))
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest, TEXT("Provide cell as {\"x\":n,\"y\":n}.")));
        return true;
    }

    Player->ServerPlaceRallyMarker(Cell);
    const auto Object = MakeShared<FJsonObject>();
    Object->SetBoolField(TEXT("ok"), true);
    Object->SetBoolField(TEXT("queued"), true);
    Object->SetObjectField(TEXT("cell"), CellJson(Cell));
    OnComplete(JsonResponse(EHttpServerResponseCodes::Ok, Object));
    return true;
}

bool UEmpireAgentApiSubsystem::HandleSession(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
{
    if (!Authorize(Request, OnComplete))
    {
        return true;
    }
    auto* Room = GetGameInstance()->GetSubsystem<UEmpireRoomSubsystem>();
    if (!Room)
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::Conflict, TEXT("Room subsystem unavailable.")));
        return true;
    }

    FString ParseError;
    const auto Body = ParseBody(Request, ParseError);
    if (!Body.IsValid())
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest, ParseError));
        return true;
    }

    FString Action;
    if (!Body->TryGetStringField(TEXT("action"), Action))
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest,
            TEXT("action must be hostTraining, hostLan, join, reconnect, leave, or return.")));
        return true;
    }

    bool bOk = true;
    FString Detail;
    if (Action.Equals(TEXT("hostTraining"), ESearchCase::IgnoreCase) ||
        Action.Equals(TEXT("training"), ESearchCase::IgnoreCase))
    {
        Room->HostTraining();
        Detail = TEXT("Opening solo training room.");
    }
    else if (Action.Equals(TEXT("hostLan"), ESearchCase::IgnoreCase) ||
        Action.Equals(TEXT("host"), ESearchCase::IgnoreCase))
    {
        Room->HostLanRoom();
        Detail = TEXT("Hosting LAN room.");
    }
    else if (Action.Equals(TEXT("join"), ESearchCase::IgnoreCase))
    {
        FString Host;
        if (!Body->TryGetStringField(TEXT("host"), Host) || Host.IsEmpty())
        {
            OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest, TEXT("join requires host.")));
            return true;
        }
        FString PortText = TEXT("7777");
        if (Body->HasTypedField<EJson::String>(TEXT("port")))
        {
            PortText = Body->GetStringField(TEXT("port"));
        }
        else if (Body->HasField(TEXT("port")))
        {
            PortText = FString::FromInt(Body->GetIntegerField(TEXT("port")));
        }
        bOk = Room->Join(Host, PortText);
        Detail = Room->GetStatus();
    }
    else if (Action.Equals(TEXT("reconnect"), ESearchCase::IgnoreCase))
    {
        bOk = Room->Reconnect();
        Detail = Room->GetStatus();
    }
    else if (Action.Equals(TEXT("leave"), ESearchCase::IgnoreCase))
    {
        Room->LeaveToFront();
        Detail = TEXT("Returning to front menu.");
    }
    else if (Action.Equals(TEXT("return"), ESearchCase::IgnoreCase))
    {
        auto* Player = LocalController();
        const auto* State = Player ? Player->GetWorld()->GetGameState<AEmpireGameState>() : nullptr;
        if (!Player || !State)
        {
            OnComplete(ErrorResponse(EHttpServerResponseCodes::Conflict, TEXT("No finished match to return from.")));
            return true;
        }
        Player->ServerReturnToRoom(State->Snapshot.RoundNumber);
        Detail = TEXT("Requested return to room.");
    }
    else
    {
        OnComplete(ErrorResponse(EHttpServerResponseCodes::BadRequest,
            TEXT("action must be hostTraining, hostLan, join, reconnect, leave, or return.")));
        return true;
    }

    const auto Object = MakeShared<FJsonObject>();
    Object->SetBoolField(TEXT("ok"), bOk);
    Object->SetStringField(TEXT("action"), Action);
    Object->SetStringField(TEXT("detail"), Detail);
    OnComplete(JsonResponse(bOk ? EHttpServerResponseCodes::Ok : EHttpServerResponseCodes::BadRequest, Object));
    return true;
}
