// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/TerTransformTransitionComponent.h"

#include "Curves/CurveFloat.h"
#include "TransformMotion/Strategy/TerTransformTransitionStrategy.h"
#include "TransformMotion/Strategy/TerTransformTransitionStrategy_Linear.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerTransformTransitionComponent)

UTerTransformTransitionComponent::UTerTransformTransitionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetComponentTickEnabled(false);
	LinearFallbackStrategy = CreateDefaultSubobject<UTerTransformTransitionStrategy_Linear>(TEXT("LinearFallbackStrategy"));
}

bool UTerTransformTransitionComponent::BeginTransitionToWorld(
	const FTransform& TargetWorldTransform,
	const FTerTransformTransitionSettings& Settings,
	int32& OutRevision,
	UTerTransformTransitionStrategy* StrategyOverride)
{
	OutRevision = INDEX_NONE;
	if (TargetWorldTransform.ContainsNaN())
	{
		UE_LOG(LogTer, Warning, TEXT("TransformTransitionComponent on '%s' received an invalid world target."), *GetNameSafe(GetOwner()));
		return false;
	}

	return BeginTransition(TargetWorldTransform, nullptr, NAME_None, FTransform::Identity, Settings, StrategyOverride, OutRevision);
}

bool UTerTransformTransitionComponent::BeginTransitionToComponent(
	USceneComponent* TargetComponent,
	const FName TargetSocketName,
	const FTransform& InTargetRelativeTransform,
	const FTerTransformTransitionSettings& Settings,
	int32& OutRevision,
	UTerTransformTransitionStrategy* StrategyOverride)
{
	OutRevision = INDEX_NONE;
	if (!ValidateTargetComponent(TargetComponent, TargetSocketName) || InTargetRelativeTransform.ContainsNaN())
	{
		UE_LOG(LogTer, Warning, TEXT("TransformTransitionComponent on '%s' received an invalid component target."), *GetNameSafe(GetOwner()));
		return false;
	}

	FTransform TargetWorldTransform;
	const FTransform ReferenceTransform = TargetSocketName.IsNone()
		? TargetComponent->GetComponentTransform()
		: TargetComponent->GetSocketTransform(TargetSocketName, RTS_World);
	TargetWorldTransform = InTargetRelativeTransform * ReferenceTransform;
	return BeginTransition(
		TargetWorldTransform,
		TargetComponent,
		TargetSocketName,
		InTargetRelativeTransform,
		Settings,
		StrategyOverride,
		OutRevision);
}

bool UTerTransformTransitionComponent::CancelTransition(const int32 ExpectedRevision)
{
	if (TransitionState != ETerTransformTransitionState::Transitioning ||
		(ExpectedRevision != INDEX_NONE && ExpectedRevision != ActiveRevision))
	{
		return false;
	}

	FinishTransition(ETerTransformTransitionResult::Cancelled);
	return true;
}

ETerTransformTransitionState UTerTransformTransitionComponent::GetTransitionState() const
{
	return TransitionState;
}

int32 UTerTransformTransitionComponent::GetActiveRevision() const
{
	return ActiveRevision;
}

float UTerTransformTransitionComponent::GetNormalizedProgress() const
{
	if (TransitionState != ETerTransformTransitionState::Transitioning)
	{
		return 0.0f;
	}

	return ActiveSettings.Duration > 0.0f
		? FMath::Clamp(ElapsedTime / ActiveSettings.Duration, 0.0f, 1.0f)
		: 1.0f;
}

bool UTerTransformTransitionComponent::GetResolvedTargetTransform(FTransform& OutTargetWorldTransform) const
{
	return TransitionState == ETerTransformTransitionState::Transitioning && GetTargetWorldTransform(OutTargetWorldTransform);
}

PRAGMA_DISABLE_OPTIMIZATION
UTerTransformTransitionStrategy* UTerTransformTransitionComponent::GetDefaultStrategy() const
{
	return IsValid(DefaultStrategy) ? DefaultStrategy.Get() : LinearFallbackStrategy.Get();
}
PRAGMA_ENABLE_OPTIMIZATION

void UTerTransformTransitionComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (TransitionState != ETerTransformTransitionState::Transitioning)
	{
		SetComponentTickEnabled(false);
		return;
	}

	FTransform TargetWorldTransform;
	if (!GetTargetWorldTransform(TargetWorldTransform))
	{
		FinishTransition(ETerTransformTransitionResult::Failed);
		return;
	}

	ElapsedTime += FMath::Max(DeltaTime, 0.0f);
	const float RawProgress = ActiveSettings.Duration > 0.0f
		? FMath::Clamp(ElapsedTime / ActiveSettings.Duration, 0.0f, 1.0f)
		: 1.0f;
	const float StrategyProgress = ActiveSettings.ProgressCurve
		? FMath::Clamp(ActiveSettings.ProgressCurve->GetFloatValue(RawProgress), 0.0f, 1.0f)
		: RawProgress;

	FTerTransformTransitionSample Sample;
	Sample.StartTransform = StartTransform;
	Sample.TargetTransform = TargetWorldTransform;
	Sample.Progress = StrategyProgress;
	Sample.Revision = ActiveRevision;
	FTransform EvaluatedTransform;
	if (!IsValid(ActiveStrategy) || !ActiveStrategy->EvaluateTransform(Sample, EvaluatedTransform) || EvaluatedTransform.ContainsNaN())
	{
		FinishTransition(ETerTransformTransitionResult::Failed);
		return;
	}

	SetWorldTransform(EvaluatedTransform);
	if (RawProgress >= 1.0f)
	{
		SetWorldTransform(TargetWorldTransform);
		FinishTransition(ETerTransformTransitionResult::Completed);
	}
}

bool UTerTransformTransitionComponent::BeginTransition(
	const FTransform& TargetWorldTransform,
	USceneComponent* TargetComponent,
	const FName TargetSocketName,
	const FTransform& InTargetRelativeTransform,
	const FTerTransformTransitionSettings& Settings,
	UTerTransformTransitionStrategy* StrategyOverride,
	int32& OutRevision)
{
	UTerTransformTransitionStrategy* SelectedStrategy = StrategyOverride ? StrategyOverride : GetDefaultStrategy();
	if (!IsValid(SelectedStrategy))
	{
		UE_LOG(LogTer, Warning, TEXT("TransformTransitionComponent on '%s' requires a valid transition strategy."), *GetNameSafe(GetOwner()));
		return false;
	}

	if (LastIssuedRevision == MAX_int32)
	{
		UE_LOG(LogTer, Warning, TEXT("TransformTransitionComponent on '%s' exhausted its revision range."), *GetNameSafe(GetOwner()));
		return false;
	}

	const int32 RequestedRevision = ++LastIssuedRevision;
	if (TransitionState == ETerTransformTransitionState::Transitioning)
	{
		TWeakObjectPtr<UTerTransformTransitionComponent> WeakThis(this);
		FinishTransition(ETerTransformTransitionResult::Superseded);
		if (!WeakThis.IsValid() || LastIssuedRevision != RequestedRevision)
		{
			return false;
		}
	}

	StartTransform = GetComponentTransform();
	StaticTargetWorldTransform = TargetWorldTransform;
	TargetRelativeTransform = InTargetRelativeTransform;
	ActiveTargetComponent = TargetComponent;
	ActiveTargetSocketName = TargetSocketName;
	ActiveStrategy = SelectedStrategy;
	ActiveSettings = Settings;
	ElapsedTime = 0.0f;
	ActiveRevision = RequestedRevision;
	OutRevision = RequestedRevision;
	bUsesDynamicTarget = IsValid(TargetComponent);
	TransitionState = ETerTransformTransitionState::Transitioning;
	SetTargetTickPrerequisite(TargetComponent);

	if (ActiveSettings.Duration <= 0.0f)
	{
		FTransform FinalTargetWorldTransform;
		if (!GetTargetWorldTransform(FinalTargetWorldTransform))
		{
			FinishTransition(ETerTransformTransitionResult::Failed);
			return false;
		}
		SetWorldTransform(FinalTargetWorldTransform);
		FinishTransition(ETerTransformTransitionResult::Completed);
	}
	else
	{
		SetComponentTickEnabled(true);
	}

	return true;
}

bool UTerTransformTransitionComponent::GetTargetWorldTransform(FTransform& OutTargetWorldTransform) const
{
	if (!bUsesDynamicTarget)
	{
		OutTargetWorldTransform = StaticTargetWorldTransform;
		return true;
	}

	const USceneComponent* TargetComponent = ActiveTargetComponent.Get();
	if (!IsValid(TargetComponent))
	{
		return false;
	}

	if (!ActiveTargetSocketName.IsNone() && !TargetComponent->DoesSocketExist(ActiveTargetSocketName))
	{
		return false;
	}

	const FTransform ReferenceTransform = ActiveTargetSocketName.IsNone()
		? TargetComponent->GetComponentTransform()
		: TargetComponent->GetSocketTransform(ActiveTargetSocketName, RTS_World);
	OutTargetWorldTransform = TargetRelativeTransform * ReferenceTransform;
	return !OutTargetWorldTransform.ContainsNaN();
}

bool UTerTransformTransitionComponent::ValidateTargetComponent(
	USceneComponent* TargetComponent,
	const FName TargetSocketName) const
{
	return IsValid(TargetComponent) && TargetComponent != this && !TargetComponent->IsAttachedTo(this) &&
		(TargetSocketName.IsNone() || TargetComponent->DoesSocketExist(TargetSocketName));
}

void UTerTransformTransitionComponent::FinishTransition(const ETerTransformTransitionResult Result)
{
	if (TransitionState != ETerTransformTransitionState::Transitioning)
	{
		return;
	}

	const int32 CompletedRevision = ActiveRevision;
	const FTransform FinalTransform = GetComponentTransform();
	TransitionState = ETerTransformTransitionState::Idle;
	SetComponentTickEnabled(false);
	ClearTargetTickPrerequisite();
	ActiveTargetComponent.Reset();
	ActiveTargetSocketName = NAME_None;
	ActiveStrategy = nullptr;
	ActiveRevision = INDEX_NONE;
	bUsesDynamicTarget = false;
	OnTransitionFinished.Broadcast(Result, CompletedRevision, FinalTransform);
}

void UTerTransformTransitionComponent::ClearTargetTickPrerequisite()
{
	if (USceneComponent* TargetComponent = PrerequisiteTargetComponent.Get())
	{
		RemoveTickPrerequisiteComponent(TargetComponent);
	}
	PrerequisiteTargetComponent.Reset();
}

void UTerTransformTransitionComponent::SetTargetTickPrerequisite(USceneComponent* TargetComponent)
{
	ClearTargetTickPrerequisite();
	if (IsValid(TargetComponent))
	{
		AddTickPrerequisiteComponent(TargetComponent);
		PrerequisiteTargetComponent = TargetComponent;
	}
}
