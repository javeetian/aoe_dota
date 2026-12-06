#include "Graybox/EmpireGrayboxVisuals.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Graybox/GrayboxMap.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace EmpireGrayboxVisuals
{
namespace
{
UInstancedStaticMeshComponent& TerrainBatch(AActor& Board, UInstancedStaticMeshComponent& Field,
    UStaticMesh& Cube, UMaterialInterface& BaseMaterial, FColor Color, bool bCastShadow)
{
    auto* Batch = NewObject<UInstancedStaticMeshComponent>(&Board, NAME_None, RF_Transient);
    Batch->SetupAttachment(&Field);
    ConfigureVisualMesh(*Batch);
    Batch->SetStaticMesh(&Cube);
    Batch->SetMaterial(0, GetPaletteTint(BaseMaterial, Color));
    Batch->SetCastShadow(bCastShadow);
    Board.AddInstanceComponent(Batch);
    Batch->RegisterComponent();
    return *Batch;
}

void AddBlock(UInstancedStaticMeshComponent& Batch, FVector At, FVector Size,
    FRotator Rotation = FRotator::ZeroRotator)
{
    Batch.AddInstance(FTransform(Rotation, At, Size / 100.0));
}
}

void AddTerrainDressing(UInstancedStaticMeshComponent& Field, UMaterialInterface& BaseMaterial)
{
    using namespace EmpireGraybox;
    AActor* Board = Field.GetOwner();
    UStaticMesh* Cube = Field.GetStaticMesh().Get();
    if (!Board || !Cube || Board->IsNetMode(NM_DedicatedServer))
    {
        return;
    }

    auto& Valley = TerrainBatch(*Board, Field, *Cube, BaseMaterial, {73, 100, 79}, false);
    AddBlock(Valley, {0, 0, -30}, {18000, 14000, 16});

    auto& Road = TerrainBatch(*Board, Field, *Cube, BaseMaterial, {129, 120, 94}, false);
    auto& Pavers = TerrainBatch(*Board, Field, *Cube, BaseMaterial, {158, 146, 115}, false);
    for (int32 X = Home.X + 1; X < Enemy.X; ++X)
    {
        const FVector Center = ToWorld({X, 0});
        AddBlock(Road, Center + FVector(0, 0, 0.25), {CellSize, 111, 0.5});
        for (const double Side : {-1.0, 1.0})
        {
            AddBlock(Pavers, Center + FVector(0, Side * 52, 1.7), {CellSize - 7, 10, 2.0});
        }
    }
    // The alternate crossing gets a lighter trail of broken pavers.
    for (int32 X = -4; X <= 4; ++X)
    {
        const FVector Center = ToWorld({X, -6});
        AddBlock(Road, Center + FVector(0, 0, 0.25), {CellSize, 67, 0.5});
        AddBlock(Pavers, Center + FVector(22, (X % 2 == 0 ? 1 : -1) * 15.0, 1.7), {45, 28, 2.1}, {0, 13, 0});
    }

    auto& Rock = TerrainBatch(*Board, Field, *Cube, BaseMaterial, {100, 114, 125}, true);
    auto& RockLight = TerrainBatch(*Board, Field, *Cube, BaseMaterial, {130, 144, 151}, true);
    for (int32 Y = -HalfHeight; Y <= HalfHeight; ++Y)
    {
        const FIntPoint Cell(0, Y);
        if (!IsRidge(Cell))
        {
            continue;
        }
        const double Side = Y % 2 == 0 ? -1.0 : 1.0;
        const FVector Center = ToWorld(Cell);
        AddBlock(Rock, Center + FVector(Side * 22, -13, 106), {101, 100, 64}, {Side * 14, Side * 18, 8});
        AddBlock(RockLight, Center + FVector(-Side * 23, 24, 114), {78, 64, 49}, {-7, Side * 26, Side * 12});
        AddBlock(RockLight, Center + FVector(Side * 65, 15, 54), {30, 55, 64}, {-18, Side * 6, 8});
    }
}
}
