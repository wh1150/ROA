// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TransformMotion/Strategy/TerTransformTransitionStrategy.h"
#include "TerTransformTransitionStrategy_Spline.generated.h"

class USplineComponent;

/** Traverses an externally owned world-space spline from its first point to its last point. */
UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerTransformTransitionStrategy_Spline : public UTerTransformTransitionStrategy
{
	GENERATED_BODY()

public:
	/** The caller must keep the transition endpoints aligned with the spline endpoints to avoid snapping. */
	UFUNCTION(BlueprintCallable, Category="Ter|TransformMotion|Spline")
	bool SetSplineComponent(USplineComponent* InSplineComponent);

	UFUNCTION(BlueprintPure, Category="Ter|TransformMotion|Spline")
	USplineComponent* GetSplineComponent() const;

	UFUNCTION(BlueprintCallable, Category="Ter|TransformMotion|Spline")
	void SetReverse(bool bInReverse);

	UFUNCTION(BlueprintPure, Category="Ter|TransformMotion|Spline")
	bool IsReverse() const;

	UFUNCTION(BlueprintPure, Category="Ter|TransformMotion|Spline")
	bool GetStartTransform(FTransform& OutTransform) const;

	UFUNCTION(BlueprintPure, Category="Ter|TransformMotion|Spline")
	bool GetEndTransform(FTransform& OutTransform) const;

	/** Returns the end transform for forward traversal and the start transform for reverse traversal. */
	UFUNCTION(BlueprintPure, Category="Ter|TransformMotion|Spline")
	bool GetDestinationTransform(FTransform& OutTransform) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Spline")
	bool bUseSplineRotation = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Spline")
	bool bUseSplineScale = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Spline")
	bool bReverse = false;

	virtual bool EvaluateTransform_Implementation(
		const FTerTransformTransitionSample& Sample,
		FTransform& OutTransform) const override;

private:
	bool GetSplineTransformAtDistance(float Distance, FTransform& OutTransform) const;

	UPROPERTY(Transient)
	TWeakObjectPtr<USplineComponent> SplineComponent;
};
