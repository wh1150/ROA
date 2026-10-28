// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerExperienceDefinition.generated.h"

class UGameFeatureAction;
class UTerExperienceActionSet;
class UTerGamePhaseDefinition;
class UTerGamePhaseAbility;
class UNiagaraSystem;

/**
 * Definition of an experience
 */
UCLASS(BlueprintType, Const)
class UTerExperienceDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UTerExperienceDefinition();

	//~UObject interface
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
	//~End of UObject interface

	//~UPrimaryDataAsset interface
#if WITH_EDITORONLY_DATA
	virtual void UpdateAssetBundleData() override;
#endif
	//~End of UPrimaryDataAsset interface

public:
	// List of Game Feature Plugins this experience wants to have active
	UPROPERTY(EditDefaultsOnly, Category = Gameplay)
	TArray<FString> GameFeaturesToEnable;

	// List of actions to perform as this experience is loaded/activated/deactivated/unloaded
	UPROPERTY(EditDefaultsOnly, Instanced, Category="Actions")
	TArray<TObjectPtr<UGameFeatureAction>> Actions;

	// List of additional action sets to compose into this experience
	UPROPERTY(EditDefaultsOnly, Category="ActionSets")
	TArray<TObjectPtr<UTerExperienceActionSet>> ActionSets;

	/** Effects that need one controlled activation before this Experience is playable. */
	UPROPERTY(EditDefaultsOnly, Category="Warmup", meta=(AssetBundles="Client"))
	TArray<TSoftObjectPtr<UNiagaraSystem>> NiagaraWarmupSystems;

	/** Human-readable group recorded when this Experience captures PSOs. */
	UPROPERTY(EditDefaultsOnly, Category="PSO", meta=(Categories="Experience.PSO"))
	FGameplayTag PSOProfileTag;

	/** Non-zero Game Usage Mask used to select this Experience's captured PSOs. */
	UPROPERTY(EditDefaultsOnly, Category="PSO", meta=(ClampMin="0"))
	int64 PSOUsageMask = 0;

	// Phase-specific GAS grants used by this experience
	UPROPERTY(EditDefaultsOnly, Category="Phase")
	TArray<TObjectPtr<UTerGamePhaseDefinition>> PhaseDefinitions;

	/** Global phase abilities hosted by the GameState ASC for this Experience. */
	UPROPERTY(EditDefaultsOnly, Category="Phase")
	TArray<TSubclassOf<UTerGamePhaseAbility>> PhaseAbilities;

	/** First global phase to activate after this Experience is ready. */
	UPROPERTY(EditDefaultsOnly, Category="Phase")
	TSubclassOf<UTerGamePhaseAbility> InitialPhaseAbility;

	/** Gameplay Experiences that use saves opt in to the save-runtime readiness barrier. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Save")
	bool bSupportsSaveRuntime = false;
};
