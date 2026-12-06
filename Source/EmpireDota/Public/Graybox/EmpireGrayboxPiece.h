#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Graybox/EmpireGrayboxTypes.h"
#include "EmpireGrayboxPiece.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class EMPIREDOTA_API AEmpireGrayboxPiece : public AActor
{
    GENERATED_BODY()

public:
    AEmpireGrayboxPiece();

    const FEmpirePieceState& GetPiece() const { return Piece; }
    FVector GetLabelLocation() const;
    void SetPiece(const FEmpirePieceState& State);
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    UFUNCTION()
    void ApplyAppearance();

    UPROPERTY(ReplicatedUsing = ApplyAppearance) FEmpirePieceState Piece;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMesh> Sphere;
    UPROPERTY() TObjectPtr<UStaticMesh> Cylinder;
    UPROPERTY() TObjectPtr<UMaterialInterface> BaseMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Tint;
    FEmpirePieceState Presented;
};
