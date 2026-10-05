// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"
#include "GameplayTagContainer.h"
#include "Engine/DataAsset.h"
#include "TerAbilitySet.generated.h"

class UTerAbilitySystemComponent;

USTRUCT(BlueprintType)
struct FTerAbilitySet_GameplayAbility
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ability")
	TSubclassOf<UGameplayAbility> Ability = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ability")
	int32 AbilityLevel = 1;

	/** Added to the granted spec's dynamic source tags so ability input can find it. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ability", meta=(Categories="Ter.Player.Input"))
	FGameplayTag InputTag;
};

USTRUCT(BlueprintType)
struct FTerAbilitySet_GameplayEffect
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	TSubclassOf<UGameplayEffect> GameplayEffect = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	float EffectLevel = 1.0f;
};

/**
 * Ter-owned data asset for granting Gameplay Abilities and Gameplay Effects.
 *
 * This intentionally does not depend on Ter's ability set or ability system
 * classes. Feature-specific assets can use this as their grant boundary.
 */
UCLASS(BlueprintType)
class TERGAME_API UTerAbilitySet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Gameplay Abilities")
	TArray<FTerAbilitySet_GameplayAbility> GrantedGameplayAbilities;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Gameplay Effects")
	TArray<FTerAbilitySet_GameplayEffect> GrantedGameplayEffects;

	/** Grants configured abilities and applies configured effects on authority. */
	void GiveToAbilitySystem(UTerAbilitySystemComponent* AbilitySystemComponent, UObject* SourceObject = nullptr) const;
};
