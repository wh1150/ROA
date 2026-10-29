#pragma once

#include "CoreMinimal.h"
#include "GameModes/TerExperienceActionAsync.h"
#include "GameplayTagContainer.h"
#include "UObject/SoftObjectPtr.h"
#include "TerGameFeatureAction_ActivateTerUI.generated.h"

class UTerUIExtensionData;
class UTerUIFontLease;
class UTerUIFontPreloadSet;
class UTerUIManagerSubsystem;
class UTerUIPolicy;
class UNKMLocalizationSubsystem;
class UTerUIActivatableWidget;
class UTerDeathScreenWidget;
enum class ETerUIFontLoadResult : uint8;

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
	TSubclassOf<UTerDeathScreenWidget> GetLoadedDeathScreenClass() const;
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
		struct FPendingPlayerActivation
		{
			TWeakObjectPtr<ULocalPlayer> LocalPlayer;
			TArray<FSimpleDelegate> Completions;
		};

		TWeakObjectPtr<UGameInstance> GameInstance;
		TWeakObjectPtr<UTerUIManagerSubsystem> Manager;
		TWeakObjectPtr<UTerUIFontLease> FontLease;
		TArray<FPendingPlayerActivation> PendingFontActivations;
		FDelegateHandle LocalPlayerAddedHandle;
		FDelegateHandle LocalPlayerRemovedHandle;
		bool bFontsReady = false;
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
	void HandleFontSetsReady(
		UTerUIManagerSubsystem* Manager,
		ETerUIFontLoadResult Result);
	void HandleLocalPlayerRemoved(UTerUIManagerSubsystem* Manager, ULocalPlayer* LocalPlayer);

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(AssetBundles="Client"))
	TSoftClassPtr<UTerUIPolicy> PolicyClass;

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(AssetBundles="Client"))
	TArray<TSoftObjectPtr<UTerUIExtensionData>> ExtensionDataAssets;

	UPROPERTY(EditAnywhere, Category="Ter UI|Fonts", meta=(AssetBundles="Client"))
	TArray<TSoftObjectPtr<UTerUIFontPreloadSet>> FontPreloadSets;

	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(TitleProperty="WidgetClass"))
	TArray<FTerExperienceUIWidget> InitialWidgets;

	/** Preloaded with this Experience; PC pushes it to Menu only while dead. */
	UPROPERTY(EditAnywhere, Category="Ter UI", meta=(AssetBundles="Client"))
	TSoftClassPtr<UTerDeathScreenWidget> DeathScreenClass;

	TArray<FActiveUIContext> ActiveUIContexts;
	TArray<FPendingLocalizationContext> PendingLocalizationContexts;
	TArray<FObservedGameInstanceContext> ObservedGameInstanceContexts;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerUIFontLease>> ActiveFontLeases;
};
