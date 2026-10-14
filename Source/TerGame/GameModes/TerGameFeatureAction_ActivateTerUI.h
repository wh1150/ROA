#pragma once

#include "CoreMinimal.h"
#include "GameModes/TerExperienceActionAsync.h"
#include "GameplayTagContainer.h"
#include "UObject/SoftObjectPtr.h"
#include "TerGameFeatureAction_ActivateTerUI.generated.h"

class UTerUIExtensionData;
class UTerUIManagerSubsystem;
class UTerUIPolicy;
class UNKMLocalizationSubsystem;
class UTerUIActivatableWidget;

/** Widgets pushed in order after the Experience policy is ready. */
USTRUCT()
struct FTerExperienceUIWidget
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(Categories="Ter.UI.Layer"))
	FGameplayTag LayerTag;

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(AssetBundles="Client"))
	TSoftClassPtr<UTerUIActivatableWidget> WidgetClass;
};

/** Activates one TerUI policy and its extension set as part of an experience. */
UCLASS(DisplayName="Activate Ter UI", EditInlineNew)
class TERGAME_API UTerGameFeatureAction_ActivateTerUI final : public UTerExperienceActionAsync
{
	GENERATED_BODY()

public:
	virtual void OnGameFeatureActivating(FGameFeatureActivatingContext& Context) override;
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
		TWeakObjectPtr<ULocalPlayer> LocalPlayer;
		int32 Handle = INDEX_NONE;
	};

	struct FPendingLocalizationContext
	{
		TWeakObjectPtr<UNKMLocalizationSubsystem> Localization;
		TWeakObjectPtr<UTerUIManagerSubsystem> Manager;
		TWeakObjectPtr<ULocalPlayer> LocalPlayer;
		FDelegateHandle ReadyHandle;
		TArray<FSimpleDelegate> Completions;
	};

	struct FObservedGameInstanceContext
	{
		TWeakObjectPtr<UGameInstance> GameInstance;
		TWeakObjectPtr<UTerUIManagerSubsystem> Manager;
		FDelegateHandle LocalPlayerAddedHandle;
		FDelegateHandle LocalPlayerRemovedHandle;
	};

	void ObserveGameInstance(UGameInstance* GameInstance, UTerUIManagerSubsystem* Manager);
	void ActivateForLocalPlayer(
		UTerUIManagerSubsystem* Manager,
		ULocalPlayer* LocalPlayer,
		FSimpleDelegate OnComplete);
	void ActivateForLocalPlayerNow(
		UTerUIManagerSubsystem* Manager,
		ULocalPlayer* LocalPlayer,
		FSimpleDelegate OnComplete);
	void HandleLocalPlayerRemoved(UTerUIManagerSubsystem* Manager, ULocalPlayer* LocalPlayer);

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(AssetBundles="Client"))
	TSoftClassPtr<UTerUIPolicy> PolicyClass;

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(AssetBundles="Client"))
	TArray<TSoftObjectPtr<UTerUIExtensionData>> ExtensionDataAssets;

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(TitleProperty="WidgetClass"))
	TArray<FTerExperienceUIWidget> InitialWidgets;

	TArray<FActiveUIContext> ActiveUIContexts;
	TArray<FPendingLocalizationContext> PendingLocalizationContexts;
	TArray<FObservedGameInstanceContext> ObservedGameInstanceContexts;
};
