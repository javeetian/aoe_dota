#include "Graybox/GrayboxRoundReport.h"

#include "EmpireGameState.h"
#include "Graybox/GrayboxMap.h"

TArray<FString> EmpireGraybox::RoundReportLines(const AEmpireGameState& State)
{
    const auto* Stats = State.GetRoundStats();
    if (!Stats || Stats->Seats.IsEmpty())
    {
        return {TEXT("Waiting for round stats...")};
    }

    TArray<FString> Rows;
    Rows.AddDefaulted();
    FEmpireResources TeamCargo;
    int32 TeamProduced = 0;
    for (const auto& Seat : Stats->Seats)
    {
        const auto* Player = State.Snapshot.Players.FindByPredicate([Id = Seat.PlayerId](const FEmpirePlayerView& Entry)
            { return Entry.PlayerId == Id; });
        const FString First = Seat.FirstMilitarySecond == INDEX_NONE ? TEXT("--")
            : FString::Printf(TEXT("%02d:%02d"), Seat.FirstMilitarySecond / 60, Seat.FirstMilitarySecond % 60);
        const auto& Cargo = Seat.Delivered;
        Rows.Add(FString::Printf(TEXT("P%d %s  |  First %s  |  %d trained  |  Delivered %d food / %d wood / %d gold"),
            Seat.PlayerId, Player ? SeatRoleName(Player->Seat) : TEXT("seat"), *First, Seat.MilitaryProduced, Cargo.Food,
            Cargo.Wood, Cargo.Gold));
        TeamProduced += Seat.MilitaryProduced;
        TeamCargo.Food += Cargo.Food;
        TeamCargo.Wood += Cargo.Wood;
        TeamCargo.Gold += Cargo.Gold;
    }
    Rows[0] = FString::Printf(TEXT("Team  |  %d trained  |  Delivered %d food / %d wood / %d gold"),
        TeamProduced, TeamCargo.Food, TeamCargo.Wood, TeamCargo.Gold);
    return Rows;
}
