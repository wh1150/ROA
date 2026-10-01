#pragma once

#include "CoreMinimal.h"
#include "GameModes/TerExperienceActionAsync.h"
#include "UObject/SoftObjectPtr.h"
#include "TerGameFeatureAction_ActivateTerUI.generated.h"

class UTerUIExtensionData;
class UTerUIManagerSubsystem;
class UTerUIPolicy;
class UNKMLocalizationSubsystem;

/** Activates one TerUI policy and its extension set as part of an experience. */
UCLASS(DisplayName="Activate Ter UI", EditInlineNew)
class TERGAME_API UTerGameFeatureAction_ActivateTerUI final : public UTerExperienceActionAsync
{
	GENERATED_BODY()

public:
	virtual void OnGameFeatureActivatingAsync(
		FGameFeatureActivatingContext& Context,
		FSimpleDelegate OnComplete) override;
	virtual void OnGameFeatureDeactivating(FGameFeatureDeactivatingContext& Context) override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

#if WITH_EDITORONLY_DATA
	virtual void AddAdditionalAssetBundleData(FAssetBundleData& AssetBundleData) override;
#endif

private:
	struct FActiveUIContext
	{
		TWeakObjectPtr<UTerUIManagerSubsystem> Manager;
		int32 Handle = INDEX_NONE;
	};

	struct FPendingLocalizationContext
	{
		TWeakObjectPtr<UNKMLocalizationSubsystem> Localization;
		FDelegateHandle ReadyHandle;
	};

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(AssetBundles="Client"))
	TSoftClassPtr<UTerUIPolicy> PolicyClass;

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(AssetBundles="Client"))
	TArray<TSoftObjectPtr<UTerUIExtensionData>> ExtensionDataAssets;

	TArray<FActiveUIContext> ActiveUIContexts;
	TArray<FPendingLocalizationContext> PendingLocalizationContexts;
};
