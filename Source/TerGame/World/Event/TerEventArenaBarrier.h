#pragma once

#include "World/Event/TerEventActiveActor.h"
#include "TerEventArenaBarrier.generated.h"

class UMaterialInterface;
class UMaterialParameterCollection;
class USplineComponent;
class USplineMeshComponent;
class UStaticMesh;

/** Spline-built physical barrier. Activation callers own when it closes and opens. */
UCLASS(Blueprintable)
class TERGAME_API ATerEventArenaBarrier : public ATerEventActiveActor
{
	GENERATED_BODY()

public:
	ATerEventArenaBarrier();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

protected:
	/** Edit the path and Closed Loop on this component. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Arena Barrier")
	TObjectPtr<USplineComponent> Spline;

	/** Height above the spline in cm. The mesh runs along X, with Z as its height. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Arena Barrier", meta=(ClampMin="0.0", Units="cm"))
	float WallHeight = 400.0f;

	/** Set in Blueprint. Author sufficient lengthwise subdivisions and collision for curved segments. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Arena Barrier")
	TObjectPtr<UStaticMesh> SegmentMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Arena Barrier")
	TObjectPtr<UMaterialInterface> WallMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Arena Barrier")
	TObjectPtr<UMaterialParameterCollection> PlayerPositionCollection;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Arena Barrier")
	FName PlayerPositionParameterName = TEXT("PlayerPosition");

	virtual void OnEventActiveChanged_Implementation(bool bActive, bool bImmediate) override;

private:
	void ApplyBarrierState(bool bActive);

	/** Serialized so cooked placed actors retain their construction-built segments. */
	UPROPERTY()
	TArray<TObjectPtr<USplineMeshComponent>> WallSegments;
};
