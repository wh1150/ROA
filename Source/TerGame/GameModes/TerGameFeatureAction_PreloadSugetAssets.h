#pragma once

#include "CoreMinimal.h"
#include "GameModes/TerExperienceActionAsync.h"
#include "GameFeaturesSubsystem.h"
#include "TerGameFeatureAction_PreloadSugetAssets.generated.h"

struct FStreamableHandle;

/** Experience action: load Suget resources after its Game Features have mounted. */
UCLASS(DisplayName="Preload Suget Assets", EditInlineNew)
class TERGAME_API UTerGameFeatureAction_PreloadSugetAssets final : public UTerExperienceActionAsync
{
	GENERATED_BODY()

public:
	virtual void OnGameFeatureActivatingAsync(
		FGameFeatureActivatingContext& Context, FSimpleDelegate OnComplete) override;
	virtual void OnGameFeatureDeactivating(FGameFeatureDeactivatingContext& Context) override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

#if WITH_EDITORONLY_DATA
	virtual void AddAdditionalAssetBundleData(FAssetBundleData& AssetBundleData) override;
#endif

private:
	UPROPERTY(EditAnywhere, Category="Suget|Body")
	TArray<TSoftObjectPtr<UObject>> BodyAssets;

	UPROPERTY(EditAnywhere, Category="Suget|Face")
	TArray<TSoftObjectPtr<UObject>> FaceAssets;

	UPROPERTY(EditAnywhere, Category="Suget|Behavior")
	TArray<TSoftObjectPtr<UObject>> BehaviorAssets;

	UPROPERTY(EditAnywhere, Category="Suget|Scan")
	TArray<TSoftObjectPtr<UObject>> ScanAssets;

	UPROPERTY(EditAnywhere, Category="Suget|Ping UI")
	TArray<TSoftObjectPtr<UObject>> PingAssets;

	UPROPERTY(EditAnywhere, Category="Suget|Customization")
	TArray<TSoftObjectPtr<UObject>> CustomizationAssets;

	UPROPERTY(EditAnywhere, Category="Suget|Shared")
	TArray<TSoftObjectPtr<UObject>> SharedAssets;

	void CollectAssetPaths(TArray<FSoftObjectPath>& OutPaths, bool bIncludeClientAssets = true) const;

	// Retain resources for each Experience world independently, including multi-PIE.
	TMap<FGameFeatureStateChangeContext, TSharedPtr<FStreamableHandle>> ActiveLoads;
};
