// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Items/TerItemFragment.h"
#include "GameplayTagContainer.h"
#include "UObject/SoftObjectPtr.h"
#include "TerItemFragment_AnimationData.generated.h"

class UTerAttackMotionPreset;
class UTerGuardMotionData;
class UTerItemDefinition;
class FDataValidationContext;

/** Optional animation data supplied while this item is equipped. */
UCLASS()
class TERGAME_API UTerItemFragment_AnimationData : public UTerItemFragment
{
	GENERATED_BODY()

public:
	/** Attack preset keys must be descendants of this root. Required when a preset is supplied. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Animation", meta=(Categories="Ter.Item.Equipment"))
	FGameplayTag AttackTagRoot;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Animation", meta=(AssetBundles="Equipped"))
	TSoftObjectPtr<UTerAttackMotionPreset> AttackMotionPreset;

	/** Unset means this weapon cannot guard. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Animation", meta=(AssetBundles="Equipped"))
	TSoftObjectPtr<UTerGuardMotionData> GuardMotionData;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
