#include "Graybox/EmpireGrayboxArena.h"

#include "Algo/Reverse.h"
#include "Graybox/GrayboxMap.h"

bool AEmpireGrayboxArena::IsPassable(FIntPoint Cell) const
{
    return EmpireGraybox::InBounds(Cell) && !BlockedCells.Contains(Cell);
}

bool AEmpireGrayboxArena::HasLine(FIntPoint From, FIntPoint To) const
{
    const int32 Dx = FMath::Abs(To.X - From.X);
    const int32 Dy = -FMath::Abs(To.Y - From.Y);
    const int32 StepX = From.X < To.X ? 1 : -1;
    const int32 StepY = From.Y < To.Y ? 1 : -1;
    int32 Error = Dx + Dy;
    while (From != To)
    {
        const int32 NextError = Error * 2;
        if (NextError >= Dy)
        {
            Error += Dy;
            From.X += StepX;
        }
        if (NextError <= Dx)
        {
            Error += Dx;
            From.Y += StepY;
        }
        if (From != To && BlockedCells.Contains(From))
        {
            return false;
        }
    }
    return true;
}

bool AEmpireGrayboxArena::FindPath(FIntPoint Start, FIntPoint Target, int32 Reach, TArray<FIntPoint>& Path) const
{
    Path.Reset();
    if (!IsPassable(Start) || !EmpireGraybox::InBounds(Target))
    {
        return false;
    }

    TArray<FIntPoint> Open{Start};
    TMap<FIntPoint, FIntPoint> Previous;
    Previous.Add(Start, Start);
    for (int32 Index = 0; Index < Open.Num(); ++Index)
    {
        const FIntPoint Cell = Open[Index];
        if (EmpireGraybox::Distance(Cell, Target) <= Reach && HasLine(Cell, Target))
        {
            for (FIntPoint Cursor = Cell; Cursor != Start; Cursor = Previous.FindChecked(Cursor))
            {
                Path.Add(Cursor);
            }
            Algo::Reverse(Path);
            return true;
        }
        for (const FIntPoint Delta : EmpireGraybox::Directions)
        {
            const FIntPoint Next = Cell + Delta;
            if (IsPassable(Next) && !Previous.Contains(Next))
            {
                Previous.Add(Next, Cell);
                Open.Add(Next);
            }
        }
    }
    return false;
}

AEmpireGrayboxArena::ETravel AEmpireGrayboxArena::Travel(
    AEmpireGrayboxPiece& Piece, FAgent& Agent, FIntPoint Goal, int32 Reach, float Delta)
{
    if (!Agent.bHasPath || Agent.PathGoal != Goal || Agent.PathReach != Reach)
    {
        Agent.bHasPath = FindPath(EmpireGraybox::ToCell(Piece.GetActorLocation()), Goal, Reach, Agent.Path);
        Agent.PathGoal = Goal;
        Agent.PathReach = Reach;
        Agent.NextCell = 0;
        if (!Agent.bHasPath)
        {
            return ETravel::Blocked;
        }
    }

    const auto& State = Piece.GetPiece();
    double Budget = EmpireGraybox::UnitStyle(State.Unit).Speed * Delta;
    while (Budget > 0 && Agent.Path.IsValidIndex(Agent.NextCell))
    {
        FVector Waypoint = EmpireGraybox::ToWorld(Agent.Path[Agent.NextCell]);
        if (Agent.NextCell == Agent.Path.Num() - 1 && State.RuleId > 0)
        {
            // Spread friendly units around a shared destination without blocking each other's cells.
            Waypoint += FVector(State.RuleId % 3 - 1, (State.RuleId / 3) % 3 - 1, 0) * 23.0;
        }
        const FVector Offset = Waypoint - Piece.GetActorLocation();
        const double Distance = Offset.Size();
        if (Distance > Budget)
        {
            Piece.SetActorLocation(Piece.GetActorLocation() + Offset * (Budget / Distance));
            return ETravel::Moving;
        }
        Piece.SetActorLocation(Waypoint);
        Budget -= Distance;
        ++Agent.NextCell;
    }
    return Agent.Path.IsValidIndex(Agent.NextCell) ? ETravel::Moving : ETravel::Arrived;
}
