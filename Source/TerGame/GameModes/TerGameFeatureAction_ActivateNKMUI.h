#pragma once

#include "CoreMinimal.h"
#include "GameModes/TerExperienceActionAsync.h"
#include "UObject/SoftObjectPtr.h"
#include "TerGameFeatureAction_ActivateNKMUI.generated.h"

class UNKMUIExtensionData;
class UNKMUIManagerSubsystem;
class UNKMUIPolicy;
class UNKMLocalizationSubsystem;

/** Activates one NKMUI policy and its extension set as part of an experience. */
UCLASS(DisplayName="Activate NKM UI", EditInlineNew)
class TERGAME_API UTerGameFeatureAction_ActivateNKMUI final : public UTerExperienceActionAsync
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
		TWeakObjectPtr<UNKMUIManagerSubsystem> Manager;
		int32 Handle = INDEX_NONE;
	};

	struct FPendingLocalizationContext
	{
		TWeakObjectPtr<UNKMLocalizationSubsystem> Localization;
		FDelegateHandle ReadyHandle;
	};

	UPROPERTY(EditAnywhere, Category="NKM UI", meta=(AssetBundles="Client"))
	TSoftClassPtr<UNKMUIPolicy> PolicyClass;

	UPROPERTY(EditAnywhere, Category="NKM UI", meta=(AssetBundles="Client"))
	TArray<TSoftObjectPtr<UNKMUIExtensionData>> ExtensionDataAssets;

	TArray<FActiveUIContext> ActiveUIContexts;
	TArray<FPendingLocalizationContext> PendingLocalizationContexts;
};
