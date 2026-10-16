// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/Effect/TerPresentationTransitionEffect_Move.h"

#include "TerLogChannels.h"
#include "TransformMotion/Strategy/TerTransformTransitionStrategy.h"
#include "TransformMotion/TerTransformTransitionComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPresentationTransitionEffect_Move)

void UTerPresentationTransitionEffect_Move::StartEffect_Implementation(const FTerPresentationTransitionContext& Context)
{
	TransitionComponent = Context.TransitionComponent;
	TransitionRevision = INDEX_NONE;
	UTerTransformTransitionComponent* Transition = Context.TransitionComponent;
	if (!Transition)
	{
		return;
	}

	if (!Transition->BeginTransitionToComponent(
		Context.TargetComponent,
		Context.TargetSocketName,
		Context.TargetRelativeTransform,
		Settings,
		TransitionRevision,
		Strategy))
	{
		// This unit claimed the weapon's placement, so it must still end at the new place.
		UE_LOG(LogTer, Warning, TEXT("Move transition effect on '%s' could not begin; snapping to the target."), *GetNameSafe(Context.Owner));
		TransitionRevision = INDEX_NONE;
		Transition->SetRelativeTransform(Context.TargetRelativeTransform);
	}
}

bool UTerPresentationTransitionEffect_Move::TickEffect_Implementation(const float DeltaTime)
{
	return !IsMoving();
}

void UTerPresentationTransitionEffect_Move::StopEffect_Implementation(const ETerPresentationEffectStopReason Reason)
{
	if (IsMoving())
	{
		TransitionComponent->CancelTransition(TransitionRevision);
	}
	TransitionComponent.Reset();
	TransitionRevision = INDEX_NONE;
}

bool UTerPresentationTransitionEffect_Move::IsMoving() const
{
	const UTerTransformTransitionComponent* Transition = TransitionComponent.Get();
	return Transition && TransitionRevision != INDEX_NONE &&
		Transition->GetTransitionState() == ETerTransformTransitionState::Transitioning &&
		Transition->GetActiveRevision() == TransitionRevision;
}
