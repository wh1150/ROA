// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "TransformMotion/Effect/TerPresentationTransitionEffect.h"
#include "TransformMotion/TerTransformTransitionTypes.h"
#include "TerPresentationTransitionEffect_Move.generated.h"

class UTerTransformTransitionStrategy;

/** Moves the real weapon from its old place to the new one along a transform transition strategy. */
UCLASS(meta=(DisplayName="Move"), HideCategories=(Target))
class TERGAME_API UTerPresentationTransitionEffect_Move : public UTerPresentationTransitionEffect
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Move")
	FTerTransformTransitionSettings Settings;

	/** Path between the two places. When unset, the transition component's default (Linear) is used. */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category="Move")
	TObjectPtr<UTerTransformTransitionStrategy> Strategy;

	virtual ETerPresentationEffectTarget GetEffectTarget() const override { return ETerPresentationEffectTarget::Real; }
	virtual bool DrivesRealTransform() const override { return true; }

protected:
	virtual void StartEffect_Implementation(const FTerPresentationTransitionContext& Context) override;
	virtual bool TickEffect_Implementation(float DeltaTime) override;
	virtual void StopEffect_Implementation(ETerPresentationEffectStopReason Reason) override;

private:
	bool IsMoving() const;

	TWeakObjectPtr<UTerTransformTransitionComponent> TransitionComponent;
	int32 TransitionRevision = INDEX_NONE;
};
