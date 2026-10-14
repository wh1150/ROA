#pragma once

#include "CoreMinimal.h"
#include "GameFeatureAction.h"
#include "GameFeaturesSubsystem.h"
#include "GameplayTagContainer.h"
#include "UObject/SoftObjectPtr.h"
#include "TerGameFeatureAction_AddTerUIExtensions.generated.h"

class UGameInstance;
class ULocalPlayer;
class UTerUIActivatableWidget;
class UTerUIExtensionData;
class UTerUIFontLease;
class UTerUIFontPreloadSet;
class UTerUIManagerSubsystem;
enum class ETerUIFontLoadResult : uint8;

/** A screen pushed into a local player's existing TerUI root layout. */
USTRUCT()
struct FTerGameFeatureUILayout
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(Categories="Ter.UI.Layer"))
	FGameplayTag LayerTag;

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(AssetBundles="Client"))
	TSoftClassPtr<UTerUIActivatableWidget> WidgetClass;
};

/**
 * Adds screens and UI Extension data while a Game Feature is active.
 *
 * Unlike Activate Ter UI, this action never replaces the active UI policy. It is
 * intended for GameFeatureData.Actions and mirrors Lyra's additive UI composition.
 */
UCLASS(DisplayName="Add Ter UI", EditInlineNew)
class TERGAME_API UTerGameFeatureAction_AddTerUIExtensions final : public UGameFeatureAction
{
	GENERATED_BODY()

public:
	virtual void OnGameFeatureActivating(FGameFeatureActivatingContext& Context) override;
	virtual void OnGameFeatureDeactivating(FGameFeatureDeactivatingContext& Context) override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

#if WITH_EDITORONLY_DATA
	virtual void AddAdditionalAssetBundleData(FAssetBundleData& AssetBundleData) override;
#endif

private:
	struct FActiveManagerContext
	{
		struct FActiveLayoutWidget
		{
			TWeakObjectPtr<ULocalPlayer> LocalPlayer;
			FGameplayTag LayerTag;
			FSoftObjectPath WidgetClassPath;
			TWeakObjectPtr<UTerUIActivatableWidget> Widget;
		};

		TWeakObjectPtr<UTerUIManagerSubsystem> Manager;
		TWeakObjectPtr<UTerUIFontLease> FontLease;
		TArray<TSoftObjectPtr<UTerUIExtensionData>> AcquiredExtensionData;
		TArray<FActiveLayoutWidget> ActiveLayoutWidgets;
		FDelegateHandle RootLayoutAddedHandle;
		bool bFontsReady = false;
	};

	struct FPerContextData
	{
		FDelegateHandle GameInstanceStartHandle;
		TArray<FActiveManagerContext> ActiveManagers;
	};

	void AddToGameInstance(UGameInstance* GameInstance, FPerContextData& ContextData);
	void AddLayoutWidgetsForPlayer(
		UTerUIManagerSubsystem* Manager,
		FActiveManagerContext& ActiveManager,
		ULocalPlayer* LocalPlayer);
	void HandleRootLayoutAdded(UTerUIManagerSubsystem* Manager, ULocalPlayer* LocalPlayer);
	void HandleFontSetsReady(UTerUIManagerSubsystem* Manager, ETerUIFontLoadResult Result);
	void HandleGameInstanceStart(
		UGameInstance* GameInstance,
		FGameFeatureStateChangeContext ChangeContext);
	void ReleaseContext(FPerContextData& ContextData);

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(TitleProperty="WidgetClass"))
	TArray<FTerGameFeatureUILayout> LayoutWidgets;

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(AssetBundles="Client"))
	TArray<TSoftObjectPtr<UTerUIExtensionData>> ExtensionDataAssets;

	UPROPERTY(EditAnywhere, Category="Ter UI|Fonts", meta=(AssetBundles="Client"))
	TArray<TSoftObjectPtr<UTerUIFontPreloadSet>> FontPreloadSets;

	TMap<FGameFeatureStateChangeContext, FPerContextData> ContextDataByActivation;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerUIFontLease>> ActiveFontLeases;
};
