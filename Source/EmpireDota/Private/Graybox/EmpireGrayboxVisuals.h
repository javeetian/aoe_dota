#pragma once

#include "CoreMinimal.h"
#include "Graybox/EmpireGrayboxTypes.h"

class UAnimSequence;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMesh;
class UStaticMesh;
class UStaticMeshComponent;

namespace EmpireGrayboxVisuals
{
enum class EShape : uint8 { Cube, Sphere, Cylinder, Cone };
enum class ELayer : uint8 { Body, Ground, LeftStride, RightStride };

struct FPart
{
    EShape Shape;
    ELayer Layer;
    FTransform Transform;
    FColor Color;
};

using FKit = TArray<FPart, TInlineAllocator<40>>;

// Shapes are authored in board centimeters, with +X forward and Z=0 at ground level.
FKit MakeKit(const FEmpirePieceState& State);

// Nation-keyed Content mesh from the asset factory, e.g. /Game/Units/France/Swordsman.
// Returns null when the asset is missing so graybox kits remain the fallback.
UStaticMesh* LoadAuthoredUnitMesh(const FEmpirePieceState& State);
USkeletalMesh* LoadAuthoredUnitSkeletalMesh(const FEmpirePieceState& State);
USkeletalMesh* LoadAuthoredUnitSkeletalMeshNamed(const FEmpirePieceState& State, const TCHAR* AssetStem);
UAnimSequence* LoadAuthoredUnitAnim(const FEmpirePieceState& State, const TCHAR* AnimName);
UAnimSequence* LoadAuthoredUnitAnimNamed(const FEmpirePieceState& State, const TCHAR* AnimName);
UAnimSequence* LoadAuthoredUnitAnimInFolder(const FEmpirePieceState& State, const TCHAR* SubFolder, const TCHAR* AnimName);
bool IsMountedUnit(const FEmpirePieceState& State);

void ConfigureVisualMesh(UStaticMeshComponent& Mesh);
UMaterialInstanceDynamic* GetPaletteTint(UMaterialInterface& BaseMaterial, FColor Color);

// Optional board hook, called once after the field and ridge have been laid out.
void AddTerrainDressing(UInstancedStaticMeshComponent& Field, UMaterialInterface& BaseMaterial);
}
