#include "GameModes/TerGameFeatureAction_AddTerUIExtensions.h"

#include "AssetRegistry/AssetBundleData.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFeaturesSubsystemSettings.h"
#include "Misc/DataValidation.h"
#include "UI/TerUIActivatableWidget.h"
#include "UI/TerUIExtensionData.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameFeatureAction_AddTerUIExtensions)

void UTerGameFeatureAction_AddTerUIExtensions::OnGameFeatureActivating(
	FGameFeatureActivatingContext& Context)
{
	FPerContextData& ContextData = ContextDataByActivation.FindOrAdd(Context);
	if (!ContextData.GameInstanceStartHandle.IsValid())
	{
		ContextData.GameInstanceStartHandle = FWorldDelegates::OnStartGameInstance.AddUObject(
			this,
			&ThisClass::HandleGameInstanceStart,
			FGameFeatureStateChangeContext(Context));
	}

	for (const FWorldContext& WorldContext : GEngine->GetWorldContexts())
	{
		if (Context.ShouldApplyToWorldContext(WorldContext) && WorldContext.OwningGameInstance)
		{
			AddToGameInstance(WorldContext.OwningGameInstance, ContextData);
		}
	}
}

void UTerGameFeatureAction_AddTerUIExtensions::OnGameFeatureDeactivating(
	FGameFeatureDeactivatingContext& Context)
{
	FPerContextData ContextData;
	if (ContextDataByActivation.RemoveAndCopyValue(Context, ContextData))
	{
		ReleaseContext(ContextData);
	}
	Super::OnGameFeatureDeactivating(Context);
}

void UTerGameFeatureAction_AddTerUIExtensions::AddToGameInstance(
	UGameInstance* GameInstance,
	FPerContextData& ContextData)
{
	UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
	if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	UTerUIManagerSubsystem* Manager = GameInstance->GetSubsystem<UTerUIManagerSubsystem>();
	if (!Manager || ContextData.ActiveManagers.ContainsByPredicate(
		[Manager](const FActiveManagerContext& Entry)
		{
			return Entry.Manager.Get() == Manager;
		}))
	{
		return;
	}

	FActiveManagerContext& ActiveManager = ContextData.ActiveManagers.AddDefaulted_GetRef();
	ActiveManager.Manager = Manager;
	const TWeakObjectPtr<UTerUIManagerSubsystem> WeakManager(Manager);
	ActiveManager.RootLayoutAddedHandle = Manager->OnRootLayoutAdded().AddWeakLambda(
		this,
		[this, WeakManager](ULocalPlayer* LocalPlayer)
		{
			HandleRootLayoutAdded(WeakManager.Get(), LocalPlayer);
		});
	for (const TSoftObjectPtr<UTerUIExtensionData>& ExtensionData : ExtensionDataAssets)
	{
		if (!ExtensionData.IsNull())
		{
			ActiveManager.AcquiredExtensionData.AddUnique(ExtensionData);
			Manager->AcquireExtensionsFromData(ExtensionData);
		}
	}
	for (ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
	{
		if (Manager->IsPolicyInitializedForPlayer(LocalPlayer))
		{
			AddLayoutWidgetsForPlayer(Manager, ActiveManager, LocalPlayer);
		}
	}
}

void UTerGameFeatureAction_AddTerUIExtensions::AddLayoutWidgetsForPlayer(
	UTerUIManagerSubsystem* Manager,
	FActiveManagerContext& ActiveManager,
	ULocalPlayer* LocalPlayer)
{
	if (!Manager || !LocalPlayer)
	{
		return;
	}
	for (const FTerGameFeatureUILayout& Entry : LayoutWidgets)
	{
		const TSubclassOf<UTerUIActivatableWidget> WidgetClass = Entry.WidgetClass.Get();
		UTerUIActivatableWidget* Widget = WidgetClass
			? Manager->PushWidgetForPlayer(LocalPlayer, Entry.LayerTag, WidgetClass)
			: nullptr;
		if (!Widget)
		{
			UE_LOG(LogTemp, Error,
				TEXT("GAMEFEATURE: Failed to add TerUI layout '%s' to '%s' for '%s'."),
				*Entry.WidgetClass.ToString(), *Entry.LayerTag.ToString(), *GetNameSafe(LocalPlayer));
			continue;
		}
		FActiveManagerContext::FActiveLayoutWidget& ActiveWidget =
			ActiveManager.ActiveLayoutWidgets.AddDefaulted_GetRef();
		ActiveWidget.LocalPlayer = LocalPlayer;
		ActiveWidget.LayerTag = Entry.LayerTag;
		ActiveWidget.Widget = Widget;
	}
}

void UTerGameFeatureAction_AddTerUIExtensions::HandleRootLayoutAdded(
	UTerUIManagerSubsystem* Manager,
	ULocalPlayer* LocalPlayer)
{
	if (!Manager || !LocalPlayer)
	{
		return;
	}
	for (TPair<FGameFeatureStateChangeContext, FPerContextData>& Pair : ContextDataByActivation)
	{
		for (FActiveManagerContext& ActiveManager : Pair.Value.ActiveManagers)
		{
			if (ActiveManager.Manager.Get() == Manager)
			{
				AddLayoutWidgetsForPlayer(Manager, ActiveManager, LocalPlayer);
			}
		}
	}
}

void UTerGameFeatureAction_AddTerUIExtensions::HandleGameInstanceStart(
	UGameInstance* GameInstance,
	FGameFeatureStateChangeContext ChangeContext)
{
	if (!GameInstance)
	{
		return;
	}
	const FWorldContext* WorldContext = GameInstance->GetWorldContext();
	FPerContextData* ContextData = ContextDataByActivation.Find(ChangeContext);
	if (WorldContext && ContextData && ChangeContext.ShouldApplyToWorldContext(*WorldContext))
	{
		AddToGameInstance(GameInstance, *ContextData);
	}
}

void UTerGameFeatureAction_AddTerUIExtensions::ReleaseContext(FPerContextData& ContextData)
{
	FWorldDelegates::OnStartGameInstance.Remove(ContextData.GameInstanceStartHandle);
	ContextData.GameInstanceStartHandle.Reset();
	for (FActiveManagerContext& ActiveManager : ContextData.ActiveManagers)
	{
		if (UTerUIManagerSubsystem* Manager = ActiveManager.Manager.Get())
		{
			Manager->OnRootLayoutAdded().Remove(ActiveManager.RootLayoutAddedHandle);
			for (const FActiveManagerContext::FActiveLayoutWidget& ActiveWidget :
				ActiveManager.ActiveLayoutWidgets)
			{
				if (UTerUIActivatableWidget* Widget = ActiveWidget.Widget.Get())
				{
					Manager->RemoveWidgetForPlayer(
						ActiveWidget.LocalPlayer.Get(), ActiveWidget.LayerTag, Widget);
				}
			}
			for (const TSoftObjectPtr<UTerUIExtensionData>& ExtensionData :
				ActiveManager.AcquiredExtensionData)
			{
				Manager->ReleaseExtensionsFromData(ExtensionData);
			}
		}
	}
	ContextData.ActiveManagers.Reset();
}

#if WITH_EDITOR
EDataValidationResult UTerGameFeatureAction_AddTerUIExtensions::IsDataValid(
	FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	for (const FTerGameFeatureUILayout& Entry : LayoutWidgets)
	{
		if (!Entry.LayerTag.IsValid() || Entry.WidgetClass.IsNull())
		{
			Context.AddError(NSLOCTEXT(
				"TerGameFeature",
				"InvalidUILayout",
				"Each Add Ter UI layout requires a layer tag and widget class."));
			Result = EDataValidationResult::Invalid;
		}
	}
	TSet<FSoftObjectPath> SeenPaths;
	for (const TSoftObjectPtr<UTerUIExtensionData>& ExtensionData : ExtensionDataAssets)
	{
		if (ExtensionData.IsNull())
		{
			Context.AddError(NSLOCTEXT(
				"TerGameFeature",
				"NullUIExtensionData",
				"Add Ter UI Extensions contains an empty Extension Data entry."));
			Result = EDataValidationResult::Invalid;
			continue;
		}
		const FSoftObjectPath Path = ExtensionData.ToSoftObjectPath();
		if (SeenPaths.Contains(Path))
		{
			Context.AddWarning(FText::Format(
				NSLOCTEXT(
					"TerGameFeature",
					"DuplicateUIExtensionData",
					"Duplicate TerUI Extension Data: {0}"),
				FText::FromString(Path.ToString())));
		}
		SeenPaths.Add(Path);
	}
	return Result;
}
#endif

#if WITH_EDITORONLY_DATA
void UTerGameFeatureAction_AddTerUIExtensions::AddAdditionalAssetBundleData(
	FAssetBundleData& AssetBundleData)
{
	Super::AddAdditionalAssetBundleData(AssetBundleData);
	const FName ClientBundle = UGameFeaturesSubsystemSettings::LoadStateClient;
	for (const FTerGameFeatureUILayout& Entry : LayoutWidgets)
	{
		if (!Entry.WidgetClass.IsNull())
		{
			AssetBundleData.AddBundleAsset(
				ClientBundle,
				Entry.WidgetClass.ToSoftObjectPath().GetAssetPath());
		}
	}
	for (const TSoftObjectPtr<UTerUIExtensionData>& ExtensionData : ExtensionDataAssets)
	{
		if (ExtensionData.IsNull())
		{
			continue;
		}
		AssetBundleData.AddBundleAsset(
			ClientBundle,
			ExtensionData.ToSoftObjectPath().GetAssetPath());
		if (const UTerUIExtensionData* LoadedData = ExtensionData.LoadSynchronous())
		{
			TArray<FTerUIExtensionEntry> Entries;
			LoadedData->GetExtensionEntries(Entries);
			for (const FTerUIExtensionEntry& Entry : Entries)
			{
				if (!Entry.WidgetClass.IsNull())
				{
					AssetBundleData.AddBundleAsset(
						ClientBundle,
						Entry.WidgetClass.ToSoftObjectPath().GetAssetPath());
				}
			}
		}
	}
}
#endif
