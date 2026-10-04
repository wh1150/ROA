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
#include "TerLogChannels.h"
#include "UI/TerUIExtensionData.h"
#include "UI/TerUIManagerSettings.h"
#include "UI/TerUIPolicy.h"
#include "UI/TerUIRootLayout.h"
#include "UI/TerUIActivatableWidget.h"
#include "UI/TerUITagList.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameFeatureAction_ActivateTerUI)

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

void UTerGameFeatureAction_ActivateTerUI::OnGameFeatureActivatingAsync(
	FGameFeatureActivatingContext& Context,
	FSimpleDelegate OnComplete)
{
	struct FActivationTarget
	{
		TWeakObjectPtr<UGameInstance> GameInstance;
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

		ULocalPlayer* LocalPlayer = WorldContext.OwningGameInstance->GetFirstGamePlayer();
		UTerUIManagerSubsystem* Manager =
			WorldContext.OwningGameInstance->GetSubsystem<UTerUIManagerSubsystem>();
		if (!LocalPlayer || !Manager)
		{
			UE_LOG(LogTerExperience, Error,
				TEXT("EXPERIENCE: TerUI activation skipped for world '%s'; LocalPlayer=%s Manager=%s"),
				*GetNameSafe(World), *GetNameSafe(LocalPlayer), *GetNameSafe(Manager));
			continue;
		}
		if (ActiveUIContexts.ContainsByPredicate(
			[Manager](const FActiveUIContext& ActiveContext)
			{
				return ActiveContext.Manager.Get() == Manager;
			}))
		{
			continue;
		}
		Targets.Add({WorldContext.OwningGameInstance, Manager, LocalPlayer});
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
		auto ActivateTarget = [this, Target, CompletionState]()
		{
			UTerUIManagerSubsystem* Manager = Target.Manager.Get();
			ULocalPlayer* LocalPlayer = Target.LocalPlayer.Get();
			if (!Manager || !LocalPlayer)
			{
				CompletionState->CompleteOne();
				return;
			}

			const int32 Handle = Manager->ActivateExperienceUI(
				LocalPlayer,
				PolicyClass,
				ExtensionDataAssets,
				FTerUIExperienceActivationCompleted::CreateWeakLambda(
					this,
					[this, Target, CompletionState](const ETerUIAsyncResult Result, const int32 ExperienceHandle)
					{
						if (Result != ETerUIAsyncResult::Succeeded)
						{
							UE_LOG(LogTerExperience, Error,
								TEXT("EXPERIENCE: TerUI activation %d completed with result %d."),
								ExperienceHandle, static_cast<int32>(Result));
						}
						else if (UTerUIManagerSubsystem* ReadyManager = Target.Manager.Get())
						{
							// The Client bundle has already loaded these classes. Never display
							// initial screens before the policy/layout activation completes.
							for (const FTerExperienceUIWidget& Entry : InitialWidgets)
							{
								if (!Entry.WidgetClass.Get() || !ReadyManager->PushWidget(Entry.LayerTag, Entry.WidgetClass.Get()))
								{
									UE_LOG(LogTerExperience, Error, TEXT("EXPERIENCE: Failed to push initial UI '%s' to '%s'."),
										*Entry.WidgetClass.ToString(), *Entry.LayerTag.ToString());
								}
							}
						}
						CompletionState->CompleteOne();
					}));

			if (Handle != INDEX_NONE)
			{
				ActiveUIContexts.Add({Manager, Handle});
			}
		};

		UGameInstance* GameInstance = Target.GameInstance.Get();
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
			}
			ActivateTarget();
			continue;
		}

		FPendingLocalizationContext& Pending = PendingLocalizationContexts.AddDefaulted_GetRef();
		Pending.Localization = Localization;
		Pending.ReadyHandle = Localization->OnStringTablesReadyNative.AddWeakLambda(
			this,
			[this, Localization, ActivateTarget]() mutable
			{
				if (!Localization->AreStringTablesReady())
				{
					UE_LOG(LogTerExperience, Error,
						TEXT("EXPERIENCE: TerUI activation continues after %d String Table preload failure(s)."),
						Localization->GetFailedTableCount());
				}
				PendingLocalizationContexts.RemoveAllSwap(
					[Localization](const FPendingLocalizationContext& Entry)
					{
						return Entry.Localization.Get() == Localization;
					});
				ActivateTarget();
			});
	}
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
	}
	PendingLocalizationContexts.Reset();
	ActiveUIContexts.RemoveAllSwap([&Context](const FActiveUIContext& ActiveContext)
	{
		UTerUIManagerSubsystem* Manager = ActiveContext.Manager.Get();
		UGameInstance* GameInstance = Manager ? Manager->GetGameInstance() : nullptr;
		UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
		const FWorldContext* WorldContext = World ? GEngine->GetWorldContextFromWorld(World) : nullptr;
		if (!Manager || !WorldContext || Context.ShouldApplyToWorldContext(*WorldContext))
		{
			if (Manager)
			{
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
	return Result;
}
#endif

#if WITH_EDITORONLY_DATA
void UTerGameFeatureAction_ActivateTerUI::AddAdditionalAssetBundleData(
	FAssetBundleData& AssetBundleData)
{
	Super::AddAdditionalAssetBundleData(AssetBundleData);
	const FName ClientBundle = UGameFeaturesSubsystemSettings::LoadStateClient;
	for (const FTerExperienceUIWidget& Entry : InitialWidgets)
	{
		if (!Entry.WidgetClass.IsNull())
		{
			AssetBundleData.AddBundleAsset(ClientBundle, Entry.WidgetClass.ToSoftObjectPath().GetAssetPath());
		}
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
}
#endif
