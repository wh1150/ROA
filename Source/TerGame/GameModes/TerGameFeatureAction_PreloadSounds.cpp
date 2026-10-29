#include "GameModes/TerGameFeatureAction_PreloadSounds.h"

#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFeaturesSubsystemSettings.h"
#include "Sound/TerSoundCatalog.h"
#include "Sound/TerSoundSubsystem.h"
#include "TerLogChannels.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameFeatureAction_PreloadSounds)

struct UTerGameFeatureAction_PreloadSounds::FActiveSoundLoad
{
	struct FWorldRegistration
	{
		TWeakObjectPtr<UTerSoundSubsystem> Subsystem;
		TArray<TWeakObjectPtr<UTerSoundCatalog>> RegisteredCatalogs;
	};

	TSharedPtr<FStreamableHandle> Handle;
	TArray<TWeakObjectPtr<UTerSoundCatalog>> CatalogsToRegister;
	TArray<FWorldRegistration> Worlds;

	void UnregisterCatalogs()
	{
		for (FWorldRegistration& World : Worlds)
		{
			if (UTerSoundSubsystem* Subsystem = World.Subsystem.Get())
			{
				for (const TWeakObjectPtr<UTerSoundCatalog>& Catalog : World.RegisteredCatalogs)
				{
					if (Catalog.IsValid()) Subsystem->UnregisterCatalog(Catalog.Get());
				}
			}
			World.RegisteredCatalogs.Reset();
		}
	}
};

void UTerGameFeatureAction_PreloadSounds::OnGameFeatureActivatingAsync(
	FGameFeatureActivatingContext& Context, FSimpleDelegate OnComplete)
{
	Super::OnGameFeatureActivating(Context);
	const FGameFeatureStateChangeContext ChangeContext(Context);
	ReleaseActiveLoad(ChangeContext);
	const TSharedRef<FActiveSoundLoad> Load = MakeShared<FActiveSoundLoad>();
	for (const FWorldContext& WorldContext : GEngine->GetWorldContexts())
	{
		UWorld* World = WorldContext.World();
		if (!Context.ShouldApplyToWorldContext(WorldContext) || !World || !World->IsGameWorld() ||
			World->GetNetMode() == NM_DedicatedServer)
		{
			continue;
		}
		UTerSoundSubsystem* Subsystem = UTerSoundSubsystem::Get(World);
		if (!Subsystem)
		{
			UE_LOG(LogTerExperience, Error, TEXT("SOUND PRELOAD: no sound subsystem for %s; Experience loading failed."), *GetNameSafe(World));
			FailActivation(ChangeContext, FString::Printf(TEXT("SOUND PRELOAD: no sound subsystem for %s; Experience loading failed."), *GetNameSafe(World)));
			return;
		}
		if (!Load->Worlds.ContainsByPredicate([Subsystem](const FActiveSoundLoad::FWorldRegistration& Entry)
			{ return Entry.Subsystem.Get() == Subsystem; }))
		{
			Load->Worlds.AddDefaulted_GetRef().Subsystem = Subsystem;
		}
	}
	if (Load->Worlds.IsEmpty())
	{
		OnComplete.ExecuteIfBound();
		return;
	}

	TArray<FSoftObjectPath> Paths;
	for (UTerSoundCatalog* Catalog : Catalogs)
	{
		if (!IsValid(Catalog) || Catalog->Sounds.IsEmpty() || Load->CatalogsToRegister.Contains(Catalog))
		{
			UE_LOG(LogTerExperience, Error, TEXT("SOUND PRELOAD: catalogs must be nonempty, non-null and unique; Experience loading failed."));
			FailActivation(ChangeContext, FString::Printf(TEXT("SOUND PRELOAD: catalogs must be nonempty, non-null and unique; Experience loading failed.")));
			return;
		}
		Load->CatalogsToRegister.Add(Catalog);
		Catalog->CollectSoundPaths(Paths);
	}
	if (Paths.IsEmpty() || Paths.Contains(FSoftObjectPath()))
	{
		UE_LOG(LogTerExperience, Error, TEXT("SOUND PRELOAD: no sounds or a null sound reference; Experience loading failed."));
		FailActivation(ChangeContext, FString::Printf(TEXT("SOUND PRELOAD: no sounds or a null sound reference; Experience loading failed.")));
		return;
	}

	ActiveLoads.Add(ChangeContext, Load);
	const TWeakPtr<FActiveSoundLoad> WeakLoad = Load;
	Load->Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateWeakLambda(this, [this, ChangeContext, WeakLoad, OnComplete]()
		{
			const TSharedPtr<FActiveSoundLoad> CurrentLoad = WeakLoad.Pin();
			const TSharedPtr<FActiveSoundLoad>* ActiveLoad = ActiveLoads.Find(ChangeContext);
			if (!CurrentLoad || !ActiveLoad || *ActiveLoad != CurrentLoad) return;
			for (FActiveSoundLoad::FWorldRegistration& World : CurrentLoad->Worlds)
			{
				UTerSoundSubsystem* Subsystem = World.Subsystem.Get();
				if (!Subsystem)
				{
					CurrentLoad->UnregisterCatalogs();
					UE_LOG(LogTerExperience, Error, TEXT("SOUND PRELOAD: world expired during load; Experience loading failed."));
					FailActivation(ChangeContext, FString::Printf(TEXT("SOUND PRELOAD: world expired during load; Experience loading failed.")));
					return;
				}
				for (const TWeakObjectPtr<UTerSoundCatalog>& Catalog : CurrentLoad->CatalogsToRegister)
				{
					if (!Catalog.IsValid() || !Subsystem->RegisterCatalog(Catalog.Get()))
					{
						CurrentLoad->UnregisterCatalogs();
						UE_LOG(LogTerExperience, Error, TEXT("SOUND PRELOAD: failed to register %s; Experience loading failed."), *GetNameSafe(Catalog.Get()));
						FailActivation(ChangeContext, FString::Printf(TEXT("SOUND PRELOAD: failed to register %s; Experience loading failed."), *GetNameSafe(Catalog.Get())));
						return;
					}
					World.RegisteredCatalogs.Add(Catalog);
				}
			}
			UE_LOG(LogTerExperience, Log, TEXT("SOUND PRELOAD: %d catalogs ready in %d world(s)."),
				CurrentLoad->CatalogsToRegister.Num(), CurrentLoad->Worlds.Num());
			OnComplete.ExecuteIfBound();
		}), FStreamableManager::AsyncLoadHighPriority, false, true, TEXT("Sound Experience Preload"));
	if (Load->Handle)
	{
		Load->Handle->StartStalledHandle();
	}
	else
	{
		UE_LOG(LogTerExperience, Error, TEXT("SOUND PRELOAD: could not start loading; Experience loading failed."));
		FailActivation(ChangeContext, FString::Printf(TEXT("SOUND PRELOAD: could not start loading; Experience loading failed.")));
	}
}

void UTerGameFeatureAction_PreloadSounds::ReleaseActiveLoad(const FGameFeatureStateChangeContext& Context)
{
	TSharedPtr<FActiveSoundLoad> Load;
	if (ActiveLoads.RemoveAndCopyValue(Context, Load) && Load)
	{
		Load->UnregisterCatalogs();
		if (Load->Handle)
		{
			Load->Handle->CancelHandle();
			Load->Handle->ReleaseHandle();
		}
	}
}

void UTerGameFeatureAction_PreloadSounds::OnGameFeatureDeactivating(FGameFeatureDeactivatingContext& Context)
{
	ReleaseActiveLoad(Context);
	Super::OnGameFeatureDeactivating(Context);
}

#if WITH_EDITORONLY_DATA
void UTerGameFeatureAction_PreloadSounds::AddAdditionalAssetBundleData(FAssetBundleData& AssetBundleData)
{
	Super::AddAdditionalAssetBundleData(AssetBundleData);
	TArray<FSoftObjectPath> Paths;
	for (const UTerSoundCatalog* Catalog : Catalogs)
	{
		if (Catalog) Catalog->CollectSoundPaths(Paths);
	}
	for (const FSoftObjectPath& Path : Paths)
	{
		// Game Feature resources are requested after their plugin has mounted.
		if (Path.ToString().StartsWith(TEXT("/Game/")) || Path.ToString().StartsWith(TEXT("/Engine/")))
		{
			AssetBundleData.AddBundleAsset(UGameFeaturesSubsystemSettings::LoadStateClient, Path.GetAssetPath());
		}
	}
}
#endif

#if WITH_EDITOR
EDataValidationResult UTerGameFeatureAction_PreloadSounds::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	if (Catalogs.IsEmpty())
	{
		Context.AddError(NSLOCTEXT("TerSound", "EmptyPreloadCatalogs", "Sound preload requires at least one catalog."));
		Result = EDataValidationResult::Invalid;
	}
	TSet<const UTerSoundCatalog*> SeenCatalogs;
	TSet<FGameplayTag> SeenTags;
	for (const UTerSoundCatalog* Catalog : Catalogs)
	{
		if (!Catalog || SeenCatalogs.Contains(Catalog))
		{
			Context.AddError(NSLOCTEXT("TerSound", "InvalidPreloadCatalog", "Sound preload catalogs must be non-null and unique."));
			Result = EDataValidationResult::Invalid;
			continue;
		}
		SeenCatalogs.Add(Catalog);
		Result = CombineDataValidationResults(Result, Catalog->IsDataValid(Context));
		for (const auto& Pair : Catalog->Sounds)
		{
			if (SeenTags.Contains(Pair.Key))
			{
				Context.AddError(FText::Format(NSLOCTEXT("TerSound", "DuplicatePreloadTag", "Sound preload catalogs contain duplicate tag '{0}'."),
					FText::FromName(Pair.Key.GetTagName())));
				Result = EDataValidationResult::Invalid;
			}
			SeenTags.Add(Pair.Key);
		}
	}
	return Result;
}
#endif
