#include "GameModes/TerGameFeatureAction_ActivateNKMUI.h"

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
#include "UI/NKMUIExtensionData.h"
#include "UI/NKMUIManagerSettings.h"
#include "UI/NKMUIPolicy.h"
#include "UI/NKMUIRootLayout.h"
#include "UI/Subsystem/NKMUIManagerSubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameFeatureAction_ActivateNKMUI)

namespace
{
	struct FNKMUIActionCompletionState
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

void UTerGameFeatureAction_ActivateNKMUI::OnGameFeatureActivatingAsync(
	FGameFeatureActivatingContext& Context,
	FSimpleDelegate OnComplete)
{
	struct FActivationTarget
	{
		TWeakObjectPtr<UGameInstance> GameInstance;
		TWeakObjectPtr<UNKMUIManagerSubsystem> Manager;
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
		UNKMUIManagerSubsystem* Manager =
			WorldContext.OwningGameInstance->GetSubsystem<UNKMUIManagerSubsystem>();
		if (!LocalPlayer || !Manager)
		{
			UE_LOG(LogTerExperience, Error,
				TEXT("EXPERIENCE: NKMUI activation skipped for world '%s'; LocalPlayer=%s Manager=%s"),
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

	const TSharedRef<FNKMUIActionCompletionState> CompletionState =
		MakeShared<FNKMUIActionCompletionState>();
	CompletionState->PendingCount = Targets.Num();
	CompletionState->Completion = MoveTemp(OnComplete);

	for (const FActivationTarget& Target : Targets)
	{
		auto ActivateTarget = [this, Target, CompletionState]()
		{
			UNKMUIManagerSubsystem* Manager = Target.Manager.Get();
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
				FNKMUIExperienceActivationCompleted::CreateWeakLambda(
					this,
					[CompletionState](const ENKMUIAsyncResult Result, const int32 ExperienceHandle)
					{
						if (Result != ENKMUIAsyncResult::Succeeded)
						{
							UE_LOG(LogTerExperience, Error,
								TEXT("EXPERIENCE: NKMUI activation %d completed with result %d."),
								ExperienceHandle, static_cast<int32>(Result));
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
					TEXT("EXPERIENCE: NKMUI activation continues after %d String Table preload failure(s)."),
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
						TEXT("EXPERIENCE: NKMUI activation continues after %d String Table preload failure(s)."),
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

void UTerGameFeatureAction_ActivateNKMUI::OnGameFeatureDeactivating(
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
		UNKMUIManagerSubsystem* Manager = ActiveContext.Manager.Get();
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
EDataValidationResult UTerGameFeatureAction_ActivateNKMUI::IsDataValid(
	FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	const TSoftClassPtr<UNKMUIPolicy> EffectivePolicy = PolicyClass.IsNull()
		? GetDefault<UNKMUIManagerSettings>()->DefaultPolicyClass
		: PolicyClass;
	if (EffectivePolicy.IsNull())
	{
		Context.AddError(NSLOCTEXT(
			"TerExperience",
			"NKMUIMissingPolicy",
			"Activate NKM UI requires a Policy Class or an NKMUI default policy."));
		Result = EDataValidationResult::Invalid;
	}

	TSet<FSoftObjectPath> SeenExtensionPaths;
	for (const TSoftObjectPtr<UNKMUIExtensionData>& ExtensionData : ExtensionDataAssets)
	{
		if (ExtensionData.IsNull())
		{
			Context.AddError(NSLOCTEXT(
				"TerExperience",
				"NKMUINullExtension",
				"Activate NKM UI contains an empty Extension Data entry."));
			Result = EDataValidationResult::Invalid;
			continue;
		}
		const FSoftObjectPath Path = ExtensionData.ToSoftObjectPath();
		if (SeenExtensionPaths.Contains(Path))
		{
			Context.AddWarning(FText::Format(
				NSLOCTEXT("TerExperience", "NKMUIDuplicateExtension", "Duplicate NKMUI Extension Data: {0}"),
				FText::FromString(Path.ToString())));
		}
		SeenExtensionPaths.Add(Path);
	}
	return Result;
}
#endif

#if WITH_EDITORONLY_DATA
void UTerGameFeatureAction_ActivateNKMUI::AddAdditionalAssetBundleData(
	FAssetBundleData& AssetBundleData)
{
	Super::AddAdditionalAssetBundleData(AssetBundleData);
	const FName ClientBundle = UGameFeaturesSubsystemSettings::LoadStateClient;
	const TSoftClassPtr<UNKMUIPolicy> EffectivePolicy = PolicyClass.IsNull()
		? GetDefault<UNKMUIManagerSettings>()->DefaultPolicyClass
		: PolicyClass;
	if (!EffectivePolicy.IsNull())
	{
		AssetBundleData.AddBundleAsset(
			ClientBundle,
			EffectivePolicy.ToSoftObjectPath().GetAssetPath());
		if (const UClass* LoadedPolicyClass = EffectivePolicy.LoadSynchronous())
		{
			if (const UNKMUIPolicy* Policy = LoadedPolicyClass->GetDefaultObject<UNKMUIPolicy>())
			{
				const TSoftClassPtr<UNKMUIRootLayout> LayoutClass = Policy->GetLayoutClass();
				if (!LayoutClass.IsNull())
				{
					AssetBundleData.AddBundleAsset(
						ClientBundle,
						LayoutClass.ToSoftObjectPath().GetAssetPath());
				}
			}
		}
	}

	for (const TSoftObjectPtr<UNKMUIExtensionData>& ExtensionData : ExtensionDataAssets)
	{
		if (ExtensionData.IsNull())
		{
			continue;
		}
		AssetBundleData.AddBundleAsset(
			ClientBundle,
			ExtensionData.ToSoftObjectPath().GetAssetPath());
		if (const UNKMUIExtensionData* LoadedData = ExtensionData.LoadSynchronous())
		{
			TArray<FNKMUIExtensionEntry> Entries;
			LoadedData->GetExtensionEntries(Entries);
			for (const FNKMUIExtensionEntry& Entry : Entries)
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
