#pragma once

#include "CoreMinimal.h"
#include "EmpireMatchTypes.h"
#include "HttpRequestHandler.h"
#include "HttpRouteHandle.h"
#include "IHttpRouter.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "EmpireAgentApiSubsystem.generated.h"

class AEmpireGrayboxController;
class AEmpireGrayboxPiece;
struct FHttpServerRequest;

// Local loopback HTTP/JSON control plane for AI and scripts. Enabled only with -EmpireApiPort.
UCLASS()
class EMPIREDOTA_API UEmpireAgentApiSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    bool ShouldCreateSubsystem(UObject* Outer) const override;
    void Initialize(FSubsystemCollectionBase& Collection) override;
    void Deinitialize() override;

private:
    bool HandleHealth(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete);
    bool HandleState(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete);
    bool HandleCommand(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete);
    bool HandleOrder(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete);
    bool HandleRally(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete);
    bool HandleSession(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete);

    UFUNCTION()
    void CaptureCommandResult(EEmpireCommandKind Kind, EEmpireCommandResult Result);

    bool Authorize(const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete) const;
    AEmpireGrayboxController* LocalController() const;
    AEmpireGrayboxPiece* FindPiece(UWorld& World, int32 RuleId, bool bHaveCell, FIntPoint Cell) const;
    void BindRoutes();
    void UnbindRoutes();

    int32 Port = 0;
    FString Token;
    TSharedPtr<IHttpRouter> Router;
    TArray<FHttpRouteHandle> Routes;
    EEmpireCommandResult CapturedCommandResult = EEmpireCommandResult::InvalidCommand;
    bool bCapturedCommand = false;
};
