// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/SceneComponent.h"
#include "TransformMotion/TerTransformTransitionTypes.h"
#include "TerTransformTransitionComponent.generated.h"

class UTerTransformTransitionStrategy;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FTerTransformTransitionFinished,
	ETerTransformTransitionResult,
	Result,
	int32,
	Revision,
	FTransform,
	FinalTransform);

/** Moves this component between world transforms using a supplied stateless strategy. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerTransformTransitionComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UTerTransformTransitionComponent();

	/** Duration less than or equal to zero can complete synchronously; use the completion event revision as the authoritative result. */
	UFUNCTION(BlueprintCallable, Category="Ter|TransformMotion|Transition")
	bool BeginTransitionToWorld(
		const FTransform& TargetWorldTransform,
		const FTerTransformTransitionSettings& Settings,
		int32& OutRevision,
		UTerTransformTransitionStrategy* StrategyOverride = nullptr);

	/** Duration less than or equal to zero can complete synchronously; use the completion event revision as the authoritative result. */
	UFUNCTION(BlueprintCallable, Category="Ter|TransformMotion|Transition")
	bool BeginTransitionToComponent(
		USceneComponent* TargetComponent,
		FName TargetSocketName,
		const FTransform& InTargetRelativeTransform,
		const FTerTransformTransitionSettings& Settings,
		int32& OutRevision,
		UTerTransformTransitionStrategy* StrategyOverride = nullptr);

	UFUNCTION(BlueprintCallable, Category="Ter|TransformMotion|Transition")
	bool CancelTransition(int32 ExpectedRevision = -1);

	UFUNCTION(BlueprintPure, Category="Ter|TransformMotion|Transition")
	ETerTransformTransitionState GetTransitionState() const;

	UFUNCTION(BlueprintPure, Category="Ter|TransformMotion|Transition")
	int32 GetActiveRevision() const;

	UFUNCTION(BlueprintPure, Category="Ter|TransformMotion|Transition")
	float GetNormalizedProgress() const;

	UFUNCTION(BlueprintPure, Category="Ter|TransformMotion|Transition")
	bool GetResolvedTargetTransform(FTransform& OutTargetWorldTransform) const;

	/** Returns the Blueprint-authored default strategy, or the built-in Linear fallback when unset. */
	UFUNCTION(BlueprintPure, Category="Ter|TransformMotion|Transition")
	UTerTransformTransitionStrategy* GetDefaultStrategy() const;

	/** Optional Blueprint-authored strategy used when BeginTransition receives no explicit override. */
	UPROPERTY(EditAnywhere, Instanced, Category="Transition")
	TObjectPtr<UTerTransformTransitionStrategy> DefaultStrategy;

	UPROPERTY(BlueprintAssignable, Category="Ter|TransformMotion|Transition")
	FTerTransformTransitionFinished OnTransitionFinished;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool BeginTransition(
		const FTransform& TargetWorldTransform,
		USceneComponent* TargetComponent,
		FName TargetSocketName,
		const FTransform& TargetRelativeTransform,
		const FTerTransformTransitionSettings& Settings,
		UTerTransformTransitionStrategy* StrategyOverride,
		int32& OutRevision);
	bool GetTargetWorldTransform(FTransform& OutTargetWorldTransform) const;
	bool ValidateTargetComponent(USceneComponent* TargetComponent, FName TargetSocketName) const;
	void FinishTransition(ETerTransformTransitionResult Result);
	void ClearTargetTickPrerequisite();
	void SetTargetTickPrerequisite(USceneComponent* TargetComponent);

	FTransform StartTransform;
	FTransform StaticTargetWorldTransform;
	FTransform TargetRelativeTransform;
	TWeakObjectPtr<USceneComponent> ActiveTargetComponent;
	FName ActiveTargetSocketName;
	UPROPERTY(Transient)
	TObjectPtr<UTerTransformTransitionStrategy> ActiveStrategy;

	/** Native fallback kept separate so Blueprint can safely replace or clear DefaultStrategy. */
	UPROPERTY(Transient)
	TObjectPtr<UTerTransformTransitionStrategy> LinearFallbackStrategy;

	UPROPERTY(Transient)
	FTerTransformTransitionSettings ActiveSettings;
	float ElapsedTime = 0.0f;
	int32 LastIssuedRevision = 0;
	int32 ActiveRevision = INDEX_NONE;
	ETerTransformTransitionState TransitionState = ETerTransformTransitionState::Idle;
	bool bUsesDynamicTarget = false;
	TWeakObjectPtr<USceneComponent> PrerequisiteTargetComponent;
};
