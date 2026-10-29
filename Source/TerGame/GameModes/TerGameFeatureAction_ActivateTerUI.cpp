#include "GameModes/TerGameFeatureAction_ActivateTerUI.h"

#include "AssetRegistry/AssetBundleData.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFeaturesSubsystem.h"
#include "GameFeaturesSubsystemSettings.h"
#include "Misc/DataValidation.h"
#include "NKMLocalizationSubsystem.h"
#include "Player/Input/TerInputSettings.h"
#include "Player/TerPlayerController.h"
#include "UI/Death/TerDeathScreenWidget.h"
#include "TerLogChannels.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/TerUIExtensionData.h"
#include "UI/TerUIManagerSettings.h"
#include "UI/Fonts/TerUIFontPreloadSet.h"
#include "UI/TerUIPolicy.h"
#include "UI/TerUIRootLayout.h"
#include "UI/TerUIActivatableWidget.h"
#include "UI/Style/TerUIStyleSettings.h"
#include "UI/TerUITagList.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/Subsystem/TerUIFontSubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameFeatureAction_ActivateTerUI)

TSubclassOf<UTerDeathScreenWidget> UTerGameFeatureAction_ActivateTerUI::GetLoadedDeathScreenClass() const
{
	return DeathScreenClass.Get();
}

namespace
{
	struct FTerUIActionCompletionState
	{
		int32 PendingCount = 0;
		FSimpleDelegate Completion;
		bool bCompleted = false;

		void CompleteOne()
		{
			if (bCompleted || PendingCount <= 0)
			{
				return;
			}
			--PendingCount;
			if (PendingCount == 0)
			{
				bCompleted = true;
				Completion.ExecuteIfBound();
			}
		}
	};
}

void UTerGameFeatureAction_ActivateTerUI::OnGameFeatureActivating(
	FGameFeatureActivatingContext& Context)
{
	// The Experience manager calls the async entry point directly. GameFeatureData uses
	// this standard callback, so bridge it to the same implementation without blocking
	// the Game Features state machine on project-specific readiness semantics.
	OnGameFeatureActivatingAsync(Context, FSimpleDelegate());
}

void UTerGameFeatureAction_ActivateTerUI::OnGameFeatureActivatingAsync(
	FGameFeatureActivatingContext& Context,
	FSimpleDelegate OnComplete)
{
	struct FActivationTarget
	{
		TWeakObjectPtr<UTerUIManagerSubsystem> Manager;
		TWeakObjectPtr<ULocalPlayer> LocalPlayer;
	};
	TArray<FActivationTarget> Targets;
	for (const FWorldContext& WorldContext : GEngine->GetWorldContexts())
	{
		if (!Context.ShouldApplyToWorldContext(WorldContext) || !WorldContext.OwningGameInstance)
		{
			continue;
		}
		UWorld* World = WorldContext.World();
		if (!World || World->GetNetMode() == NM_DedicatedServer)
		{
			continue;
		}

		UTerUIManagerSubsystem* Manager =
			WorldContext.OwningGameInstance->GetSubsystem<UTerUIManagerSubsystem>();
		if (!Manager)
		{
			UE_LOG(LogTerExperience, Error,
				TEXT("EXPERIENCE: TerUI activation skipped for world '%s'; Manager=%s"),
				*GetNameSafe(World), *GetNameSafe(Manager));
			FailActivation(World, TEXT("The UI manager subsystem is missing."));
			return;
		}
		ObserveGameInstance(WorldContext.OwningGameInstance, Manager);
		for (ULocalPlayer* LocalPlayer : WorldContext.OwningGameInstance->GetLocalPlayers())
		{
			if (!LocalPlayer || ActiveUIContexts.ContainsByPredicate(
				[Manager, LocalPlayer](const FActiveUIContext& ActiveContext)
				{
					return ActiveContext.Manager.Get() == Manager
						&& ActiveContext.LocalPlayer.Get() == LocalPlayer;
				}))
			{
				continue;
			}
			Targets.Add({Manager, LocalPlayer});
		}
	}

	if (Targets.IsEmpty())
	{
		OnComplete.ExecuteIfBound();
		return;
	}

	const TSharedRef<FTerUIActionCompletionState> CompletionState =
		MakeShared<FTerUIActionCompletionState>();
	CompletionState->PendingCount = Targets.Num();
	CompletionState->Completion = MoveTemp(OnComplete);

	for (const FActivationTarget& Target : Targets)
	{
		ActivateForLocalPlayer(
			Target.Manager.Get(),
			Target.LocalPlayer.Get(),
			FSimpleDelegate::CreateLambda([CompletionState]()
			{
				CompletionState->CompleteOne();
			}));
	}
}

void UTerGameFeatureAction_ActivateTerUI::ObserveGameInstance(
	UGameInstance* GameInstance,
	UTerUIManagerSubsystem* Manager)
{
	if (!GameInstance || !Manager || ObservedGameInstanceContexts.ContainsByPredicate(
		[GameInstance](const FObservedGameInstanceContext& Entry)
		{
			return Entry.GameInstance.Get() == GameInstance;
		}))
	{
		return;
	}

	FObservedGameInstanceContext& Observed = ObservedGameInstanceContexts.AddDefaulted_GetRef();
	Observed.GameInstance = GameInstance;
	Observed.Manager = Manager;
	Observed.bFontsReady = FontPreloadSets.IsEmpty();
	const TWeakObjectPtr<UTerUIManagerSubsystem> WeakManager(Manager);
	Observed.LocalPlayerAddedHandle = GameInstance->OnLocalPlayerAddedEvent.AddWeakLambda(
		this,
		[this, WeakManager](ULocalPlayer* LocalPlayer)
		{
			ActivateForLocalPlayer(WeakManager.Get(), LocalPlayer, FSimpleDelegate());
		});
	Observed.LocalPlayerRemovedHandle = GameInstance->OnLocalPlayerRemovedEvent.AddWeakLambda(
		this,
		[this, WeakManager](ULocalPlayer* LocalPlayer)
		{
			HandleLocalPlayerRemoved(WeakManager.Get(), LocalPlayer);
		});

	if (!Observed.bFontsReady)
	{
		if (UTerUIFontSubsystem* FontSubsystem = GameInstance->GetSubsystem<UTerUIFontSubsystem>())
		{
			UTerUIFontLease* FontLease = FontSubsystem->AcquireFontSetsAsync(
				FontPreloadSets,
				FTerUIFontLeaseCompleted::CreateWeakLambda(
					this,
					[this, WeakManager](ETerUIFontLoadResult Result, UTerUIFontLease*)
					{
						HandleFontSetsReady(WeakManager.Get(), Result);
					}));
			Observed.FontLease = FontLease;
			ActiveFontLeases.Add(FontLease);
		}
		else
		{
			Observed.bFontsReady = true;
			UE_LOG(LogTerExperience, Error,
				TEXT("EXPERIENCE: TerUI font preload continues without a FontSubsystem for '%s'."),
				*GetNameSafe(GameInstance));
			FailActivation(GameInstance->GetWorld(), TEXT("The UI font subsystem is missing."));
		}
	}
}

void UTerGameFeatureAction_ActivateTerUI::ActivateForLocalPlayer(
	UTerUIManagerSubsystem* Manager,
	ULocalPlayer* LocalPlayer,
	FSimpleDelegate OnComplete)
{
	if (!Manager || !LocalPlayer)
	{
		OnComplete.ExecuteIfBound();
		return;
	}
	if (ActiveUIContexts.ContainsByPredicate(
		[Manager, LocalPlayer](const FActiveUIContext& Entry)
		{
			return Entry.Manager.Get() == Manager && Entry.LocalPlayer.Get() == LocalPlayer;
		}))
	{
		OnComplete.ExecuteIfBound();
		return;
	}
	if (FObservedGameInstanceContext* Observed = ObservedGameInstanceContexts.FindByPredicate(
		[Manager](const FObservedGameInstanceContext& Entry)
		{
			return Entry.Manager.Get() == Manager;
		}); Observed && !Observed->bFontsReady)
	{
		FObservedGameInstanceContext::FPendingPlayerActivation* Pending =
			Observed->PendingFontActivations.FindByPredicate(
				[LocalPlayer](const FObservedGameInstanceContext::FPendingPlayerActivation& Entry)
				{
					return Entry.LocalPlayer.Get() == LocalPlayer;
				});
		if (!Pending)
		{
			Pending = &Observed->PendingFontActivations.AddDefaulted_GetRef();
			Pending->LocalPlayer = LocalPlayer;
		}
		Pending->Completions.Add(MoveTemp(OnComplete));
		return;
	}

	UGameInstance* GameInstance = Manager->GetGameInstance();
	UNKMLocalizationSubsystem* Localization = GameInstance
		? GameInstance->GetSubsystem<UNKMLocalizationSubsystem>()
		: nullptr;
	if (!Localization || Localization->HasFinishedLoadingStringTables())
	{
		if (Localization && !Localization->AreStringTablesReady())
		{
			UE_LOG(LogTerExperience, Error,
				TEXT("EXPERIENCE: TerUI activation continues after %d String Table preload failure(s)."),
				Localization->GetFailedTableCount());
			FailActivation(GameInstance->GetWorld(), TEXT("Required localization string tables failed to load."));
			return;
		}
		ActivateForLocalPlayerNow(Manager, LocalPlayer, MoveTemp(OnComplete));
		return;
	}

	if (FPendingLocalizationContext* Existing = PendingLocalizationContexts.FindByPredicate(
		[Manager, LocalPlayer](const FPendingLocalizationContext& Entry)
		{
			return Entry.Manager.Get() == Manager && Entry.LocalPlayer.Get() == LocalPlayer;
		}))
	{
		Existing->Completions.Add(MoveTemp(OnComplete));
		return;
	}

	FPendingLocalizationContext& Pending = PendingLocalizationContexts.AddDefaulted_GetRef();
	Pending.Localization = Localization;
	Pending.Manager = Manager;
	Pending.LocalPlayer = LocalPlayer;
	Pending.Completions.Add(MoveTemp(OnComplete));
	Pending.ReadyHandle = Localization->OnStringTablesReadyNative.AddWeakLambda(
		this,
		[this, Localization, WeakManager = TWeakObjectPtr<UTerUIManagerSubsystem>(Manager),
			WeakLocalPlayer = TWeakObjectPtr<ULocalPlayer>(LocalPlayer)]()
		{
			const int32 PendingIndex = PendingLocalizationContexts.IndexOfByPredicate(
				[WeakManager, WeakLocalPlayer](const FPendingLocalizationContext& Entry)
				{
					return Entry.Manager == WeakManager && Entry.LocalPlayer == WeakLocalPlayer;
				});
			if (PendingIndex == INDEX_NONE)
			{
				return;
			}
			FPendingLocalizationContext Completed = MoveTemp(PendingLocalizationContexts[PendingIndex]);
			PendingLocalizationContexts.RemoveAtSwap(PendingIndex);
			Localization->OnStringTablesReadyNative.Remove(Completed.ReadyHandle);
			if (!Localization->AreStringTablesReady())
			{
				UE_LOG(LogTerExperience, Error,
					TEXT("EXPERIENCE: TerUI activation continues after %d String Table preload failure(s)."),
					Localization->GetFailedTableCount());
				if (const UTerUIManagerSubsystem* ReadyManager = WeakManager.Get()) FailActivation(ReadyManager->GetGameInstance()->GetWorld(), TEXT("Required localization string tables failed to load."));
				return;
			}
			FSimpleDelegate CombinedCompletion = FSimpleDelegate::CreateLambda(
				[Completions = MoveTemp(Completed.Completions)]() mutable
				{
					for (FSimpleDelegate& Completion : Completions)
					{
						Completion.ExecuteIfBound();
					}
				});
			ActivateForLocalPlayerNow(
				Completed.Manager.Get(), Completed.LocalPlayer.Get(), MoveTemp(CombinedCompletion));
		});
}

void UTerGameFeatureAction_ActivateTerUI::HandleFontSetsReady(
	UTerUIManagerSubsystem* Manager,
	ETerUIFontLoadResult Result)
{
	FObservedGameInstanceContext* Observed = ObservedGameInstanceContexts.FindByPredicate(
		[Manager](const FObservedGameInstanceContext& Entry)
		{
			return Entry.Manager.Get() == Manager;
		});
	if (!Observed)
	{
		return;
	}
	Observed->bFontsReady = true;
	if (Result != ETerUIFontLoadResult::Succeeded)
	{
		UE_LOG(LogTerExperience, Error,
			TEXT("EXPERIENCE: TerUI font preload completed with result %d for '%s'; continuing with font fallback."),
			static_cast<int32>(Result), *GetNameSafe(Manager ? Manager->GetGameInstance() : nullptr));
		if (Manager) FailActivation(Manager->GetGameInstance()->GetWorld(), TEXT("Required UI fonts failed to load."));
		return;
	}

	TArray<FObservedGameInstanceContext::FPendingPlayerActivation> PendingActivations =
		MoveTemp(Observed->PendingFontActivations);
	Observed->PendingFontActivations.Reset();
	for (FObservedGameInstanceContext::FPendingPlayerActivation& Pending : PendingActivations)
	{
		FSimpleDelegate CombinedCompletion = FSimpleDelegate::CreateLambda(
			[Completions = MoveTemp(Pending.Completions)]() mutable
			{
				for (FSimpleDelegate& Completion : Completions)
				{
					Completion.ExecuteIfBound();
				}
			});
		ActivateForLocalPlayer(Manager, Pending.LocalPlayer.Get(), MoveTemp(CombinedCompletion));
	}
}

void UTerGameFeatureAction_ActivateTerUI::ActivateForLocalPlayerNow(
	UTerUIManagerSubsystem* Manager,
	ULocalPlayer* LocalPlayer,
	FSimpleDelegate OnComplete)
{
	if (!Manager || !LocalPlayer)
	{
		OnComplete.ExecuteIfBound();
		return;
	}
	const TWeakObjectPtr<UTerUIManagerSubsystem> WeakManager(Manager);
	const TWeakObjectPtr<ULocalPlayer> WeakLocalPlayer(LocalPlayer);
	const int32 Handle = Manager->ActivateExperienceUI(
		LocalPlayer,
		PolicyClass,
		ExtensionDataAssets,
		FTerUIExperienceActivationCompleted::CreateWeakLambda(
			this,
			[this, WeakManager, WeakLocalPlayer, Completion = MoveTemp(OnComplete)](
				const ETerUIAsyncResult Result,
				const int32 ExperienceHandle) mutable
			{
				if (Result != ETerUIAsyncResult::Succeeded)
				{
					UE_LOG(LogTerExperience, Error,
						TEXT("EXPERIENCE: TerUI activation %d completed with result %d."),
						ExperienceHandle, static_cast<int32>(Result));
					if (const ULocalPlayer* Player = WeakLocalPlayer.Get()) FailActivation(Player->GetWorld(), FString::Printf(TEXT("UI activation failed (result %d)."), static_cast<int32>(Result)));
					return;
				}
				else if (UTerUIManagerSubsystem* ReadyManager = WeakManager.Get())
				{
					for (const FTerExperienceUIWidget& Entry : InitialWidgets)
					{
						if (!Entry.WidgetClass.Get()
							|| !ReadyManager->PushWidgetForPlayer(
								WeakLocalPlayer.Get(), Entry.LayerTag, Entry.WidgetClass.Get()))
						{
							UE_LOG(LogTerExperience, Error,
								TEXT("EXPERIENCE: Failed to push initial UI '%s' to '%s' for '%s'."),
								*Entry.WidgetClass.ToString(), *Entry.LayerTag.ToString(),
								*GetNameSafe(WeakLocalPlayer.Get()));
							FailActivation(ReadyManager->GetGameInstance()->GetWorld(), TEXT("Could not create required UI widget: ") + Entry.WidgetClass.ToString());
							return;
						}
					}
					if (ULocalPlayer* Player = WeakLocalPlayer.Get())
					{
						if (ATerPlayerController* PC = Cast<ATerPlayerController>(Player->GetPlayerController(Player->GetWorld())))
						{
							PC->ConfigureDeathScreen(GetLoadedDeathScreenClass(), this);
						}
					}
				}
				Completion.ExecuteIfBound();
			}));
	if (Handle != INDEX_NONE)
	{
		ActiveUIContexts.Add({Manager, LocalPlayer, Handle});
	}
}

void UTerGameFeatureAction_ActivateTerUI::HandleLocalPlayerRemoved(
	UTerUIManagerSubsystem* Manager,
	ULocalPlayer* LocalPlayer)
{
	if (LocalPlayer)
	{
		if (ATerPlayerController* PC = Cast<ATerPlayerController>(LocalPlayer->GetPlayerController(LocalPlayer->GetWorld())))
		{
			PC->ClearDeathScreenConfiguration(this);
		}
	}
	for (FObservedGameInstanceContext& Observed : ObservedGameInstanceContexts)
	{
		if (Observed.Manager.Get() != Manager)
		{
			continue;
		}
		Observed.PendingFontActivations.RemoveAllSwap(
			[LocalPlayer](FObservedGameInstanceContext::FPendingPlayerActivation& Pending)
			{
				if (Pending.LocalPlayer.Get() != LocalPlayer)
				{
					return false;
				}
				for (FSimpleDelegate& Completion : Pending.Completions)
				{
					Completion.ExecuteIfBound();
				}
				return true;
			});
	}
	PendingLocalizationContexts.RemoveAllSwap(
		[Manager, LocalPlayer](FPendingLocalizationContext& Entry)
		{
			if (Entry.Manager.Get() != Manager || Entry.LocalPlayer.Get() != LocalPlayer)
			{
				return false;
			}
			if (UNKMLocalizationSubsystem* Localization = Entry.Localization.Get())
			{
				Localization->OnStringTablesReadyNative.Remove(Entry.ReadyHandle);
			}
			for (FSimpleDelegate& Completion : Entry.Completions)
			{
				Completion.ExecuteIfBound();
			}
			return true;
		});
	ActiveUIContexts.RemoveAllSwap(
		[Manager, LocalPlayer](const FActiveUIContext& Entry)
		{
			if (Entry.Manager.Get() == Manager && Entry.LocalPlayer.Get() == LocalPlayer)
			{
				Manager->DeactivateExperienceUI(Entry.Handle);
				return true;
			}
			return false;
		});
}

void UTerGameFeatureAction_ActivateTerUI::OnGameFeatureDeactivating(
	FGameFeatureDeactivatingContext& Context)
{
	for (const FPendingLocalizationContext& Pending : PendingLocalizationContexts)
	{
		if (UNKMLocalizationSubsystem* Localization = Pending.Localization.Get())
		{
			Localization->OnStringTablesReadyNative.Remove(Pending.ReadyHandle);
		}
		for (const FSimpleDelegate& Completion : Pending.Completions)
		{
			Completion.ExecuteIfBound();
		}
	}
	PendingLocalizationContexts.Reset();
	ObservedGameInstanceContexts.RemoveAllSwap([this, &Context](const FObservedGameInstanceContext& Observed)
	{
		UGameInstance* GameInstance = Observed.GameInstance.Get();
		UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
		const FWorldContext* WorldContext = World ? GEngine->GetWorldContextFromWorld(World) : nullptr;
		if (!GameInstance || !WorldContext || Context.ShouldApplyToWorldContext(*WorldContext))
		{
			for (const FObservedGameInstanceContext::FPendingPlayerActivation& Pending :
				Observed.PendingFontActivations)
			{
				for (const FSimpleDelegate& Completion : Pending.Completions)
				{
					Completion.ExecuteIfBound();
				}
			}
			if (GameInstance)
			{
				GameInstance->OnLocalPlayerAddedEvent.Remove(Observed.LocalPlayerAddedHandle);
				GameInstance->OnLocalPlayerRemovedEvent.Remove(Observed.LocalPlayerRemovedHandle);
			}
			if (UTerUIFontLease* FontLease = Observed.FontLease.Get())
			{
				ActiveFontLeases.RemoveSingleSwap(FontLease);
				FontLease->Release();
			}
			return true;
		}
		return false;
	});
	ActiveUIContexts.RemoveAllSwap([this, &Context](const FActiveUIContext& ActiveContext)
	{
		UTerUIManagerSubsystem* Manager = ActiveContext.Manager.Get();
		UGameInstance* GameInstance = Manager ? Manager->GetGameInstance() : nullptr;
		UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
		const FWorldContext* WorldContext = World ? GEngine->GetWorldContextFromWorld(World) : nullptr;
		if (!Manager || !WorldContext || Context.ShouldApplyToWorldContext(*WorldContext))
		{
			if (Manager)
			{
				if (ULocalPlayer* Player = ActiveContext.LocalPlayer.Get())
				{
					if (ATerPlayerController* PC = Cast<ATerPlayerController>(Player->GetPlayerController(World)))
					{
						PC->ClearDeathScreenConfiguration(this);
					}
				}
				Manager->DeactivateExperienceUI(ActiveContext.Handle);
			}
			return true;
		}
		return false;
	});
	Super::OnGameFeatureDeactivating(Context);
}

#if WITH_EDITOR
EDataValidationResult UTerGameFeatureAction_ActivateTerUI::IsDataValid(
	FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	const TSoftClassPtr<UTerUIPolicy> EffectivePolicy = PolicyClass.IsNull()
		? GetDefault<UTerUIManagerSettings>()->DefaultPolicyClass
		: PolicyClass;
	if (EffectivePolicy.IsNull())
	{
		Context.AddError(NSLOCTEXT(
			"TerExperience",
			"TerUIMissingPolicy",
			"Activate Ter UI requires a Policy Class or an TerUI default policy."));
		Result = EDataValidationResult::Invalid;
	}

	TSet<FSoftObjectPath> SeenExtensionPaths;
	for (const TSoftObjectPtr<UTerUIExtensionData>& ExtensionData : ExtensionDataAssets)
	{
		if (ExtensionData.IsNull())
		{
			Context.AddError(NSLOCTEXT(
				"TerExperience",
				"TerUINullExtension",
				"Activate Ter UI contains an empty Extension Data entry."));
			Result = EDataValidationResult::Invalid;
			continue;
		}
		const FSoftObjectPath Path = ExtensionData.ToSoftObjectPath();
		if (SeenExtensionPaths.Contains(Path))
		{
			Context.AddWarning(FText::Format(
				NSLOCTEXT("TerExperience", "TerUIDuplicateExtension", "Duplicate TerUI Extension Data: {0}"),
				FText::FromString(Path.ToString())));
		}
		SeenExtensionPaths.Add(Path);
	}
	for (const FTerExperienceUIWidget& Entry : InitialWidgets)
	{
		if (Entry.WidgetClass.IsNull() || (Entry.LayerTag != UITags::UI_Layer_HUD
			&& Entry.LayerTag != UITags::UI_Layer_Menu && Entry.LayerTag != UITags::UI_Layer_Modal))
		{
			Context.AddError(NSLOCTEXT("TerExperience", "TerUIInvalidInitialWidget",
				"Each initial UI widget requires a class and a supported Ter.UI.Layer tag."));
			Result = EDataValidationResult::Invalid;
		}
	}
	TSet<FSoftObjectPath> SeenFontSetPaths;
	for (const TSoftObjectPtr<UTerUIFontPreloadSet>& FontSet : FontPreloadSets)
	{
		if (FontSet.IsNull())
		{
			Context.AddError(NSLOCTEXT("TerExperience", "TerUINullFontSet",
				"Activate Ter UI contains an empty Font Preload Set entry."));
			Result = EDataValidationResult::Invalid;
			continue;
		}
		const FSoftObjectPath Path = FontSet.ToSoftObjectPath();
		if (SeenFontSetPaths.Contains(Path))
		{
			Context.AddWarning(FText::Format(
				NSLOCTEXT("TerExperience", "TerUIDuplicateFontSet", "Duplicate Font Preload Set: {0}"),
				FText::FromString(Path.ToString())));
		}
		SeenFontSetPaths.Add(Path);
	}
	return Result;
}
#endif

#if WITH_EDITORONLY_DATA
void UTerGameFeatureAction_ActivateTerUI::AddAdditionalAssetBundleData(
	FAssetBundleData& AssetBundleData)
{
	Super::AddAdditionalAssetBundleData(AssetBundleData);
	const FName ClientBundle = UGameFeaturesSubsystemSettings::LoadStateClient;
	if (!DeathScreenClass.IsNull())
	{
		AssetBundleData.AddBundleAsset(ClientBundle, DeathScreenClass.ToSoftObjectPath().GetAssetPath());
	}
	for (const FTerExperienceUIWidget& Entry : InitialWidgets)
	{
		if (!Entry.WidgetClass.IsNull())
		{
			AssetBundleData.AddBundleAsset(ClientBundle, Entry.WidgetClass.ToSoftObjectPath().GetAssetPath());
		}
	}
	TArray<FSoftObjectPath> InputIconPaths;
	TerUIKeyIcons::GetPreloadPaths(InputIconPaths);
	for (const FSoftObjectPath& Path : InputIconPaths)
	{
		if (Path.IsValid())
		{
			AssetBundleData.AddBundleAsset(ClientBundle, Path.GetAssetPath());
		}
	}
	const FSoftObjectPath PlayerInputConfigPath =
		GetDefault<UTerInputSettings>()->PlayerInputConfig.ToSoftObjectPath();
	if (PlayerInputConfigPath.IsValid())
	{
		AssetBundleData.AddBundleAsset(ClientBundle, PlayerInputConfigPath.GetAssetPath());
	}
	TArray<FSoftObjectPath> StylePaths;
	UTerUIStyleSettings::Get().GetPreloadPaths(StylePaths);
	for (const FSoftObjectPath& Path : StylePaths)
	{
		AssetBundleData.AddBundleAsset(ClientBundle, Path.GetAssetPath());
	}
	const TSoftClassPtr<UTerUIPolicy> EffectivePolicy = PolicyClass.IsNull()
		? GetDefault<UTerUIManagerSettings>()->DefaultPolicyClass
		: PolicyClass;
	if (!EffectivePolicy.IsNull())
	{
		AssetBundleData.AddBundleAsset(
			ClientBundle,
			EffectivePolicy.ToSoftObjectPath().GetAssetPath());
		if (const UClass* LoadedPolicyClass = EffectivePolicy.LoadSynchronous())
		{
			if (const UTerUIPolicy* Policy = LoadedPolicyClass->GetDefaultObject<UTerUIPolicy>())
			{
				const TSoftClassPtr<UTerUIRootLayout> LayoutClass = Policy->GetLayoutClass();
				if (!LayoutClass.IsNull())
				{
					AssetBundleData.AddBundleAsset(
						ClientBundle,
						LayoutClass.ToSoftObjectPath().GetAssetPath());
				}
			}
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

	for (const TSoftObjectPtr<UTerUIFontPreloadSet>& FontSet : FontPreloadSets)
	{
		if (FontSet.IsNull())
		{
			continue;
		}
		AssetBundleData.AddBundleAsset(ClientBundle, FontSet.ToSoftObjectPath().GetAssetPath());
		if (const UTerUIFontPreloadSet* LoadedSet = FontSet.LoadSynchronous())
		{
			for (const FTerUIFontWarmupEntry& Entry : LoadedSet->GetEntries())
			{
				if (!Entry.Font.IsNull())
				{
					AssetBundleData.AddBundleAsset(
						ClientBundle, Entry.Font.ToSoftObjectPath().GetAssetPath());
				}
			}
		}
	}
}
#endif
