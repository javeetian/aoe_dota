#include "Graybox/EmpireGrayboxArena.h"

#include "EmpireGameState.h"
#include "Engine/World.h"
#include "Graybox/EmpireGrayboxController.h"
#include "Graybox/GrayboxMap.h"

namespace
{
constexpr int32 RallyLifetimeSeconds = 12;
constexpr int32 BaseAlertLifetimeSeconds = 8;
constexpr int32 PublishIntervalSeconds = 2;
}

EEmpireCommandResult AEmpireGrayboxArena::PlaceRallyMarker(const AEmpireGrayboxController& Player, FIntPoint Cell)
{
    using enum EEmpireCommandResult;
    auto* GameState = GetWorld()->GetGameState<AEmpireGameState>();
    if (!HasAuthority() || !GameState || GameState->Snapshot.Phase != EEmpireMatchPhase::InProgress)
    {
        return WrongPhase;
    }

    const int32 Sender = Player.GetMatchPlayerId();
    const auto& View = GameState->Snapshot;
    if (Player.GetWorld() != GetWorld() || Sender <= 0 ||
        !View.Players.ContainsByPredicate([Sender](const FEmpirePlayerView& Seat)
            { return Seat.PlayerId == Sender && Seat.bConnected; }))
    {
        return PlayerUnavailable;
    }
    if (!EmpireGraybox::InBounds(Cell))
    {
        return InvalidTarget;
    }

    constexpr auto Rally = EEmpireTeamSignalKind::Rally;
    if (const auto* Previous = GameState->FindTeamSignal(Rally, Sender);
        Previous && View.ElapsedSeconds - Previous->PublishedSecond < PublishIntervalSeconds)
    {
        return Busy;
    }
    GameState->PublishTeamSignalFromAuthority(Rally, Sender, EmpireGraybox::ToWorld(Cell), RallyLifetimeSeconds);
    return Accepted;
}

void AEmpireGrayboxArena::NotifyRaidApproaching(int32 Lead)
{
    if (auto* GameState = GetWorld()->GetGameState<AEmpireGameState>())
    {
        GameState->PublishTeamSignalFromAuthority(EEmpireTeamSignalKind::RaidApproaching, 0,
            EmpireGraybox::ToWorld(EmpireGraybox::RaidApproach), Lead);
    }
}

void AEmpireGrayboxArena::NotifyMainBaseHit(const FVector& Location)
{
    if (auto* GameState = GetWorld()->GetGameState<AEmpireGameState>())
    {
        constexpr auto Alert = EEmpireTeamSignalKind::MainBaseUnderAttack;
        const auto* Previous = GameState->FindTeamSignal(Alert, 0);
        if (!Previous || GameState->Snapshot.ElapsedSeconds - Previous->PublishedSecond >= PublishIntervalSeconds)
        {
            GameState->PublishTeamSignalFromAuthority(Alert, 0, Location, BaseAlertLifetimeSeconds);
        }
    }
}
