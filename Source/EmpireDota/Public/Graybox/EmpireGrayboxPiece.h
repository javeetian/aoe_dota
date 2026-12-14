#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "Graybox/EmpireGrayboxTypes.h"
#include "EmpireGrayboxPiece.generated.h"

class UAnimSequence;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USceneComponent;
class USkeletalMeshComponent;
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

    // Optional authority-side hook when an attack actually fires, not when it is ordered.
    UFUNCTION(NetMulticast, Unreliable)
    void MulticastPlayAttackCue(FVector_NetQuantize TargetLocation);

protected:
    void BeginPlay() override;
    void Tick(float DeltaSeconds) override;

private:
    UFUNCTION()
    void ApplyAppearance();
    void ApplySelectionShape(bool bShowGraybox);
    void RebuildVisuals();
    void RefreshVisualTick();
    UStaticMeshComponent* NewVisualPart(USceneComponent& Parent);
    void StartImpactCue();
    void UpdateAttackCue();

    UPROPERTY(ReplicatedUsing = ApplyAppearance) FEmpirePieceState Piece;
    // The original Shape component is the only selection/query proxy.
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMesh> Sphere;
    UPROPERTY() TObjectPtr<UStaticMesh> Cylinder;
    UPROPERTY() TObjectPtr<UStaticMesh> Cone;
    UPROPERTY() TObjectPtr<UMaterialInterface> BaseMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GrayboxTint;
    UPROPERTY() TObjectPtr<USceneComponent> VisualRoot;
    UPROPERTY() TObjectPtr<USceneComponent> LeftStride;
    UPROPERTY() TObjectPtr<USceneComponent> RightStride;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> VisualParts;
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> SkelVisual;
    // Mounted cavalry: horse is SkelVisual (root); rider attaches to socket_saddle.
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> RiderSkelVisual;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ImpactCue;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> AttackCue;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> IdleAnim;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> WalkAnim;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> AttackAnim;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> HorseIdleAnim;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> HorseWalkAnim;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> HorseGallopAnim;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> RiderIdleAnim;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> RiderWalkAnim;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> RiderAttackAnim;

    FEmpirePieceState Presented;
    FVector LastVisualLocation = FVector::ZeroVector;
    FVector AttackOrigin = FVector::ZeroVector;
    FVector AttackTarget = FVector::ZeroVector;
    double VisualHeight = 0.0;
    float TravelYaw = 0.0f;
    float VisualYaw = 0.0f;
    float StridePhase = 0.0f;
    float StrideHold = 0.0f;
    float StrideWeight = 0.0f;
    float HitTime = 0.0f;
    float AttackTime = 0.0f;
    bool bHasVisuals = false;
    bool bUsesSkeletal = false;
    bool bUsesMounted = false;
    bool bPlayingWalk = false;
    bool bAttackAnimLatched = false;
};
