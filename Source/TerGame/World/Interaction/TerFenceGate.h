#pragma once

#include "GameFramework/Actor.h"
#include "World/Event/TerEventActivatable.h"
#include "TerFenceGate.generated.h"

class UArrowComponent;
class UBoxComponent;
class UCurveFloat;
class USceneComponent;
class USplineComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTerWorldProgressComponent;

/** Spline points are ground joints one panel apart; each span bends one panel mesh between them, and one span is a swinging gate. */
UCLASS(Blueprintable)
class TERGAME_API ATerFenceGate : public AActor, public ITerEventActivatable
{
	GENERATED_BODY()

public:
	ATerFenceGate();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	/** External callers request opening; the gate owns its animation and collision. */
	UFUNCTION(BlueprintCallable, Category="Fence")
	void Open();

	/** Re-places every point one panel width apart along the current path (the gate span keeps the gate width). */
	UFUNCTION(CallInEditor, Category="Fence")
	void ResamplePoints();

#if WITH_EDITOR
	virtual void PostEditMove(bool bFinished) override;
#endif

	/** SetEventActive(true) opens; closing is not supported. bImmediate skips the animation. */
	virtual void SetEventActive_Implementation(bool bActive, bool bImmediate) override;
	virtual bool IsEventActive_Implementation() const override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<UTerWorldProgressComponent> WorldProgress;

	/** Points are the ground joints between panels. Closed loops are allowed. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<USplineComponent> Spline;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<USceneComponent> GatePivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<UStaticMeshComponent> GateMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<UBoxComponent> GateCollision;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<UStaticMesh> PanelMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<UStaticMesh> EndCapMesh;

	/** Swinging leaf. The mesh's +X end (bounds max X) is its hinge, as in Gate_R. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<UStaticMesh> GateStaticMesh;

	/** Off: the hinge sits on the gate span's end point. On: on its start point. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence")
	bool bHingeAtSpanStart = false;

	/** Span index (0-based) holding the gate: index 1 is between spline points 1 and 2. Past the end means no gate. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence", meta=(ClampMin="0"))
	int32 GateSegmentIndex = 1;

	/** On drag release, points are re-placed one panel width apart along the path, adding or removing points as needed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence")
	bool bAutoRespace = true;

	/** Respaced points drop onto WorldStatic geometry. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence")
	bool bSnapToGround = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence", meta=(EditCondition="bSnapToGround", ClampMin="0.0", Units="cm"))
	float GroundTraceUp = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence", meta=(EditCondition="bSnapToGround", ClampMin="0.0", Units="cm"))
	float GroundTraceDown = 500.0f;

	/** Signed rotation about the hinge. The editor arrow shows which side the leaf swings to. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence", meta=(ClampMin="-170.0", ClampMax="170.0", Units="deg"))
	float OpenAngle = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence", meta=(ClampMin="0.01", Units="s"))
	float OpenDuration = 1.0f;

	/** X: normalized time (0..1), Y: opening progress (0..1). Unset uses smooth acceleration/deceleration. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fence")
	TObjectPtr<UCurveFloat> OpenCurve;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Fence")
	bool bOpened = false;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UArrowComponent> OpenDirectionArrow;
#endif

private:
	UFUNCTION()
	void HandleProgressResolved(bool bCompleted);

	void ApplyGateRotation();
	FVector SnapToGround(const FVector& LocalPoint) const;
	void RespacePoints();

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> FencePanels;

	UPROPERTY()
	FQuat ClosedGateRotation = FQuat::Identity;

	UPROPERTY()
	bool bHasGateSpan = false;

	float OpenAlpha = 0.0f;
	float OpenTimeAlpha = 0.0f;
};
