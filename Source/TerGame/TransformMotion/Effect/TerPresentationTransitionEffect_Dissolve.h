// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TransformMotion/Effect/TerPresentationTransitionEffect.h"
#include "TerPresentationTransitionEffect_Dissolve.generated.h"

class UCurveFloat;

/**
 * Drives a scalar material parameter on the target's meshes: the real weapon dissolves in, the ghost dissolves out.
 * Materials without the parameter are left unchanged.
 */
UCLASS(meta=(DisplayName="Dissolve"))
class TERGAME_API UTerPresentationTransitionEffect_Dissolve : public UTerPresentationTransitionEffect
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dissolve")
	FName ParameterName = TEXT("DissolveAmount");

	/** Parameter value of a fully visible weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dissolve")
	float VisibleValue = 0.0f;

	/** Parameter value of a fully dissolved weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dissolve")
	float HiddenValue = 1.0f;

	/** Seconds for a full change between visible and hidden. A partial change takes a proportional share. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dissolve", meta=(ClampMin="0.0"))
	float Duration = 0.25f;

	/** Seconds before the change starts. The target keeps its starting visibility meanwhile. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dissolve", meta=(ClampMin="0.0"))
	float Delay = 0.0f;

	/** Optional curve that remaps normalized change time (0..1) to change progress (0..1). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dissolve")
	TObjectPtr<UCurveFloat> Curve;

	virtual float GetTargetVisibility() const override { return CurrentVisibility; }

protected:
	virtual void StartEffect_Implementation(const FTerPresentationTransitionContext& Context) override;
	virtual bool TickEffect_Implementation(float DeltaTime) override;
	virtual void StopEffect_Implementation(ETerPresentationEffectStopReason Reason) override;

private:
	void ApplyVisibility(float Visibility);

	TArray<TWeakObjectPtr<UMeshComponent>> TargetMeshes;
	float StartVisibility = 1.0f;
	float EndVisibility = 1.0f;
	float CurrentVisibility = 1.0f;
	float ChangeDuration = 0.0f;
	float ElapsedTime = 0.0f;
};
