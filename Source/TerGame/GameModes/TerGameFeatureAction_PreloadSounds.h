#pragma once

#include "CoreMinimal.h"
#include "GameModes/TerExperienceActionAsync.h"
#include "GameFeaturesSubsystem.h"
#include "TerGameFeatureAction_PreloadSounds.generated.h"

class UTerSoundCatalog;

/** Loads sound assets after Game Features mount, then registers them before Experience readiness. */
UCLASS(DisplayName="Preload Sound Catalogs", EditInlineNew)
class TERGAME_API UTerGameFeatureAction_PreloadSounds final : public UTerExperienceActionAsync
{
	GENERATED_BODY()

public:
	virtual void OnGameFeatureActivatingAsync(
		FGameFeatureActivatingContext& Context, FSimpleDelegate OnComplete) override;
	virtual void OnGameFeatureDeactivating(FGameFeatureDeactivatingContext& Context) override;

	UPROPERTY(EditAnywhere, Category="Sound")
	TArray<TObjectPtr<UTerSoundCatalog>> Catalogs;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

#if WITH_EDITORONLY_DATA
	virtual void AddAdditionalAssetBundleData(FAssetBundleData& AssetBundleData) override;
#endif

private:
	struct FActiveSoundLoad;
	void ReleaseActiveLoad(const FGameFeatureStateChangeContext& Context);

	// Each Experience/PIE context retains its own assets and registration ownership.
	TMap<FGameFeatureStateChangeContext, TSharedPtr<FActiveSoundLoad>> ActiveLoads;
};
