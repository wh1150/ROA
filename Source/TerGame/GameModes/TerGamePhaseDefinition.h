// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Templates/SubclassOf.h"

#include "TerGamePhaseDefinition.generated.h"

class UGameplayAbility;
class UGameplayEffect;

USTRUCT(BlueprintType)
struct TERGAME_API FTerPhaseAbilityGrant
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category="Ability")
	TSubclassOf<UGameplayAbility> Ability;

	UPROPERTY(EditDefaultsOnly, Category="Ability", meta=(ClampMin="1"))
	int32 AbilityLevel = 1;

	UPROPERTY(EditDefaultsOnly, Category="Ability")
	bool bActivateOnEnter = false;
};

/** Content-driven GAS configuration applied while a Ter phase is active. */
UCLASS(BlueprintType, Const)
class TERGAME_API UTerGamePhaseDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UTerGamePhaseDefinition();

	UPROPERTY(EditDefaultsOnly, Category="Phase")
	FGameplayTag PhaseTag;

	/** Effects applied when the phase starts. Persistent effects are removed on phase exit. */
	UPROPERTY(EditDefaultsOnly, Category="GAS")
	TArray<TSubclassOf<UGameplayEffect>> GameplayEffectsToApply;

	/** Abilities granted for the lifetime of the phase. */
	UPROPERTY(EditDefaultsOnly, Category="GAS")
	TArray<FTerPhaseAbilityGrant> GameplayAbilitiesToGrant;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
