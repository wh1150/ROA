// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Items/TerItemFragment.h"
#include "TransformMotion/TerPresentationMotionTypes.h"
#include "UObject/SoftObjectPtr.h"
#include "TerItemFragment_WeaponPresentation.generated.h"

class ATerPresentationActor;
class UTerItemDefinition;
class UTerPresentationTransitionEffect;
class FDataValidationContext;

/** Weapon actor presentation data used by UTerWeaponPresentationComponent. */
UCLASS()
class TERGAME_API UTerItemFragment_WeaponPresentation : public UTerItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Presentation", meta=(AssetBundles="Equipped"))
	TSoftClassPtr<ATerPresentationActor> PresentationActorClass;

	/** Optional character mesh socket used as the Stowed reference. Missing or unset sockets fall back to the owner root. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Presentation")
	FName StowedTargetSocketName;

	/** Offset relative to StowedTargetSocketName, or to the owner root when using the fallback. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Presentation")
	FTransform StowedTargetTransform;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Presentation")
	FTerTransformFollowSettings FollowSettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Presentation")
	FTerFloatingMotionSettings FloatingMotionSettings;

	/** Weapon actor alignment applied before the attack motion's socket-relative offset. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Presentation")
	FTransform ActionRelativeTransform;

	/**
	 * Effect units played together when the weapon moves between Stowed and Action, or jumps to catch up while Stowed.
	 * Each unit acts on the real weapon or on a ghost copy left at the old place. Empty: the weapon snaps.
	 * A new hand socket in Action plays none of them; the character's weapon presentation transition moves the weapon.
	 */
	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly, Category="Weapon|Presentation|Transition")
	TArray<TObjectPtr<UTerPresentationTransitionEffect>> TransitionEffects;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
