#pragma once

#include "GameFramework/Actor.h"
#include "World/Event/TerEventActivatable.h"
#include "TerFoldingFence.generated.h"

class UBoxComponent;
class UCurveFloat;
class USplineComponent;
class UStaticMesh;
class UStaticMeshComponent;

USTRUCT()
struct FTerFoldingFencePanel
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY()
	TObjectPtr<UBoxComponent> Collision;

	UPROPERTY()
	FQuat ClosedRotation = FQuat::Identity;

	UPROPERTY()
	FVector MeshOffset = FVector::ZeroVector;

	UPROPERTY()
	float Length = 0.0f;
};

/** An open spline of rigid panels that folds into a zigzag at its first point. */
UCLASS(Blueprintable)
class TERGAME_API ATerFoldingFence : public AActor, public ITerEventActivatable
{
	GENERATED_BODY()

public:
	ATerFoldingFence();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category="Fence")
	void Open();

	/** SetEventActive(true) opens; closing is not supported. bImmediate skips the animation. */
	virtual void SetEventActive_Implementation(bool bActive, bool bImmediate) override;
	virtual bool IsEventActive_Implementation() const override;

protected:
	/** Points form straight spans; the first point is the fixed folding anchor. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<USplineComponent> Spline;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<UStaticMesh> PanelMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<UStaticMesh> EndCapMesh;

	/** Negative values fold to the other side of the path. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence", meta=(ClampMin="-89.0", ClampMax="89.0", Units="deg"))
	float FoldAngle = 85.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence", meta=(ClampMin="0.01", Units="s"))
	float OpenDuration = 1.5f;

	/** X: normalized time (0..1), Y: fold progress (0..1). Unset uses smooth acceleration/deceleration. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<UCurveFloat> OpenCurve;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Fence")
	bool bOpened = false;

private:
	void ApplyFold();

	UPROPERTY()
	TArray<FTerFoldingFencePanel> Panels;

	UPROPERTY()
	FVector AnchorLocation = FVector::ZeroVector;

	float OpenAlpha = 0.0f;
	float OpenTimeAlpha = 0.0f;
};
