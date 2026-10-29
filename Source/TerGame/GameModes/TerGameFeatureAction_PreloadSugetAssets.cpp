#include "GameModes/TerGameFeatureAction_PreloadSugetAssets.h"

#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFeaturesSubsystemSettings.h"
#include "TerLogChannels.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

void UTerGameFeatureAction_PreloadSugetAssets::CollectAssetPaths(TArray<FSoftObjectPath>& OutPaths, bool bIncludeClientAssets) const
{
	for (const TArray<TSoftObjectPtr<UObject>>* Group :
		{ &BodyAssets, &FaceAssets, &BehaviorAssets, &ScanAssets, &PingAssets, &CustomizationAssets, &SharedAssets })
	{
		if (!bIncludeClientAssets &&
			(Group == &FaceAssets || Group == &ScanAssets || Group == &PingAssets || Group == &CustomizationAssets)) continue;
		for (const TSoftObjectPtr<UObject>& Asset : *Group)
		{
			OutPaths.AddUnique(Asset.ToSoftObjectPath());
		}
	}
}

void UTerGameFeatureAction_PreloadSugetAssets::OnGameFeatureActivatingAsync(
	FGameFeatureActivatingContext& Context, FSimpleDelegate OnComplete)
{
	Super::OnGameFeatureActivating(Context);
	const FGameFeatureStateChangeContext ChangeContext(Context);
	bool bIncludeClientAssets = true;
	for (const FWorldContext& WorldContext : GEngine->GetWorldContexts())
	{
		if (Context.ShouldApplyToWorldContext(WorldContext) && WorldContext.World() && WorldContext.World()->IsGameWorld())
		{
			bIncludeClientAssets = WorldContext.World()->GetNetMode() != NM_DedicatedServer;
			break;
		}
	}
	TArray<FSoftObjectPath> Paths;
	CollectAssetPaths(Paths, bIncludeClientAssets);
	if (Paths.IsEmpty() || Paths.Contains(FSoftObjectPath()))
	{
		UE_LOG(LogTerExperience, Error, TEXT("SUGET PRELOAD: resource groups are empty or contain null references; Experience loading failed."));
		FailActivation(ChangeContext, FString::Printf(TEXT("SUGET PRELOAD: resource groups are empty or contain null references; Experience loading failed.")));
		return;
	}

	TSharedPtr<FStreamableHandle>& Handle = ActiveLoads.FindOrAdd(ChangeContext);
	if (Handle) Handle->CancelHandle();
	Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateWeakLambda(this, [this, ChangeContext, Paths, OnComplete]()
		{
			if (!ActiveLoads.Contains(ChangeContext)) return;
			bool bAllLoaded = true;
			for (const FSoftObjectPath& Path : Paths)
			{
				if (!Path.ResolveObject())
				{
					UE_LOG(LogTerExperience, Error, TEXT("SUGET PRELOAD: failed to load %s; Experience loading failed."), *Path.ToString());
					FailActivation(ChangeContext, FString::Printf(TEXT("SUGET PRELOAD: failed to load %s; Experience loading failed."), *Path.ToString()));
					bAllLoaded = false;
				}
			}
			if (bAllLoaded)
			{
				UE_LOG(LogTerExperience, Log, TEXT("SUGET PRELOAD: %d assets ready."), Paths.Num());
				OnComplete.ExecuteIfBound();
			}
		}), FStreamableManager::AsyncLoadHighPriority, false, true, TEXT("Suget Experience Preload"));
	if (Handle)
	{
		Handle->StartStalledHandle();
	}
	else
	{
		UE_LOG(LogTerExperience, Error, TEXT("SUGET PRELOAD: could not start loading; Experience loading failed."));
		FailActivation(ChangeContext, FString::Printf(TEXT("SUGET PRELOAD: could not start loading; Experience loading failed.")));
	}
}

#if WITH_EDITORONLY_DATA
void UTerGameFeatureAction_PreloadSugetAssets::AddAdditionalAssetBundleData(FAssetBundleData& AssetBundleData)
{
	Super::AddAdditionalAssetBundleData(AssetBundleData);
	TArray<FSoftObjectPath> Paths;
	CollectAssetPaths(Paths);
	TArray<FSoftObjectPath> ServerPaths;
	CollectAssetPaths(ServerPaths, false);
	for (const FSoftObjectPath& Path : Paths)
	{
		// Plugin resources are loaded by the activation barrier after Game Feature mounting.
		if (Path.ToString().StartsWith(TEXT("/Game/")) || Path.ToString().StartsWith(TEXT("/Engine/")))
		{
			AssetBundleData.AddBundleAsset(UGameFeaturesSubsystemSettings::LoadStateClient, Path.GetAssetPath());
			if (ServerPaths.Contains(Path))
			{
				AssetBundleData.AddBundleAsset(UGameFeaturesSubsystemSettings::LoadStateServer, Path.GetAssetPath());
			}
		}
	}
}
#endif

void UTerGameFeatureAction_PreloadSugetAssets::OnGameFeatureDeactivating(FGameFeatureDeactivatingContext& Context)
{
	TSharedPtr<FStreamableHandle> Handle;
	if (ActiveLoads.RemoveAndCopyValue(Context, Handle) && Handle)
	{
		Handle->CancelHandle();
		Handle->ReleaseHandle();
	}
	Super::OnGameFeatureDeactivating(Context);
}

#if WITH_EDITOR
EDataValidationResult UTerGameFeatureAction_PreloadSugetAssets::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	TArray<FSoftObjectPath> Paths;
	CollectAssetPaths(Paths);
	if (Paths.IsEmpty() || Paths.Contains(FSoftObjectPath()))
	{
		Context.AddError(NSLOCTEXT("TerSuget", "InvalidPreloadAssets", "Suget preload groups must contain at least one asset and no null references."));
		return EDataValidationResult::Invalid;
	}
	return CombineDataValidationResults(Result, EDataValidationResult::Valid);
}
#endif
