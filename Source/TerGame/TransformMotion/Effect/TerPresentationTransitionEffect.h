// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameplayTagContainer.h"
#include "TransformMotion/TerPresentationActor.h"
#include "TerPresentationTransitionEffect.generated.h"

class AActor;
class UMeshComponent;
class USceneComponent;
class UTerTransformTransitionComponent;

/** The presented object an effect unit acts on while a weapon changes place. */
UENUM(BlueprintType)
enum class ETerPresentationEffectTarget : uint8
{
	/** The weapon itself, already attached at its new place. Effects on it make it appear. */
	Real,
	/** A temporary copy left at the old place. Effects on it make it disappear; it is returned when they finish. */
	Ghost
};

UENUM(BlueprintType)
enum class ETerPresentationTransitionReason : uint8
{
	/** Between Stowed and Action. A new hand socket in Action plays no effects. */
	StateChange,
	/** The Stowed weapon jumped to catch up because it fell too far behind or got stuck. */
	Reposition
};

UENUM(BlueprintType)
enum class ETerPresentationEffectStopReason : uint8
{
	/** The unit reported that it finished. */
	Completed,
	/** A newer transition replaced the effects on the real weapon. */
	Superseded,
	/** The presented weapon is being removed. */
	Removed
};

/** What an effect unit receives when its transition starts. */
USTRUCT(BlueprintType)
struct FTerPresentationTransitionContext
{
	GENERATED_BODY()

	/** Actor that presents the weapon (the character). */
	UPROPERTY(BlueprintReadOnly, Category="Transition")
	TObjectPtr<AActor> Owner;

	/** The unit's target: the real weapon actor or its ghost. Null when the weapon is presented without an actor. */
	UPROPERTY(BlueprintReadOnly, Category="Transition")
	TObjectPtr<ATerPresentationActor> PresentationActor;

	/** Meshes of the unit's target. */
	UPROPERTY(BlueprintReadOnly, Category="Transition")
	TArray<TObjectPtr<UMeshComponent>> Meshes;

	/** Places the real weapon. A unit that drives it must leave it at the new place. */
	UPROPERTY(BlueprintReadOnly, Category="Transition")
	TObjectPtr<UTerTransformTransitionComponent> TransitionComponent;

	/** The real weapon's new attach parent. */
	UPROPERTY(BlueprintReadOnly, Category="Transition")
	TObjectPtr<USceneComponent> TargetComponent;

	UPROPERTY(BlueprintReadOnly, Category="Transition")
	FName TargetSocketName;

	/** The real weapon's transform relative to TargetComponent (and TargetSocketName) at the new place. */
	UPROPERTY(BlueprintReadOnly, Category="Transition")
	FTransform TargetRelativeTransform;

	UPROPERTY(BlueprintReadOnly, Category="Transition")
	ETerWeaponPresentationState FromState = ETerWeaponPresentationState::Stowed;

	UPROPERTY(BlueprintReadOnly, Category="Transition")
	ETerWeaponPresentationState ToState = ETerWeaponPresentationState::Stowed;

	/** Action that requested the Action state, for example the attack tag. Empty when unknown or when stowing. */
	UPROPERTY(BlueprintReadOnly, Category="Transition")
	FGameplayTag ActionTag;

	/** Hand socket of the Action state. None when stowing. */
	UPROPERTY(BlueprintReadOnly, Category="Transition")
	FName ActionSocketName;

	UPROPERTY(BlueprintReadOnly, Category="Transition")
	ETerPresentationTransitionReason Reason = ETerPresentationTransitionReason::StateChange;

	/** Target visibility (0..1) when the unit starts. The real weapon starts hidden; a ghost inherits the real weapon's visibility. */
	UPROPERTY(BlueprintReadOnly, Category="Transition")
	float InitialVisibility = 1.0f;
};

/**
 * One visual unit of a weapon's change of place. A weapon declares a list of units; each unit acts on the real weapon
 * or on its ghost, and all units of a transition run together. The listed objects are templates: each transition
 * checks out independent runtime copies, so overlapping transitions never share execution state.
 * StartEffect must initialize ALL execution state on every call, including target references, timers and material
 * outputs. A stopped instance may be reused. Unverified Blueprint-derived effects keep per-transition duplication.
 */
UCLASS(Abstract, Blueprintable, EditInlineNew, DefaultToInstanced, CollapseCategories)
class TERGAME_API UTerPresentationTransitionEffect : public UObject
{
	GENERATED_BODY()

public:
	virtual ETerPresentationEffectTarget GetEffectTarget() const { return Target; }

	/** True when the unit places the real weapon itself. Otherwise the real weapon snaps to its new place. */
	virtual bool DrivesRealTransform() const { return false; }

	/** Visibility (0..1) the unit currently leaves on its target. */
	virtual float GetTargetVisibility() const { return 1.0f; }

	/** Initializes all execution state, even when this instance has already run on another target. */
	UFUNCTION(BlueprintNativeEvent, Category="Ter|Presentation|Transition")
	void StartEffect(const FTerPresentationTransitionContext& Context);

	/**
	 * Returns true when finished. A unit on the real weapon may keep returning false to last until the next transition.
	 * A unit on the ghost must finish: ghosts are not replaced by newer transitions and live until their units end.
	 */
	UFUNCTION(BlueprintNativeEvent, Category="Ter|Presentation|Transition")
	bool TickEffect(float DeltaTime);

	/** Called once after StartEffect, however the unit ends. A unit on the real weapon must leave it fully visible. */
	UFUNCTION(BlueprintNativeEvent, Category="Ter|Presentation|Transition")
	void StopEffect(ETerPresentationEffectStopReason Reason);

	virtual UWorld* GetWorld() const override;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Target")
	ETerPresentationEffectTarget Target = ETerPresentationEffectTarget::Real;

private:
	friend class UTerWeaponPresentationComponent;
	/** Distinguishes a reused instance from an older reentrant snapshot. */
	uint64 ExecutionSerial = 0;
};
