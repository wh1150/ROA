// Copyright Epic Games, Inc. All Rights Reserved.

#include "System/TerAssetManager.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/StreamableManager.h"
#include "HAL/PlatformTime.h"
#include "Items/TerItemGradeSettings.h"
#include "Items/TerItemGradeStyleSet.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/ScopeLock.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Sound/TerGameplayAudioSettings.h"
#include "UI/FrontEnd/TerGameUserSettings.h"
#include "UI/Style/TerUIStyleSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerAssetManager)

const FName FTerBundles::Equipped(TEXT("Equipped"));
const FName FTerBundles::Pickup(TEXT("Pickup"));

static FAutoConsoleCommand CVarDumpLoadedAssets(
	TEXT("Ter.DumpLoadedAssets"),
	TEXT("Shows all assets loaded and retained by the Ter Ter asset manager."),
	FConsoleCommandDelegate::CreateStatic(UTerAssetManager::DumpLoadedAssets));

UTerAssetManager::UTerAssetManager()
{
}

UTerAssetManager& UTerAssetManager::Get()
{
	check(GEngine);

	if (UTerAssetManager* Singleton = Cast<UTerAssetManager>(GEngine->AssetManager))
	{
		return *Singleton;
	}

	UE_LOG(LogTemp, Fatal, TEXT("Invalid AssetManagerClassName. Expected /Script/TerGame.TerAssetManager."));
	return *NewObject<UTerAssetManager>();
}

UObject* UTerAssetManager::SynchronousLoadAsset(const FSoftObjectPath& AssetPath)
{
	if (!AssetPath.IsValid())
	{
		return nullptr;
	}

	if (ShouldLogAssetLoads())
	{
		UE_LOG(LogTemp, Log, TEXT("Synchronously loading asset [%s]"), *AssetPath.ToString());
	}

	if (UAssetManager::IsInitialized())
	{
		return UAssetManager::GetStreamableManager().LoadSynchronous(AssetPath, false);
	}

	return AssetPath.TryLoad();
}

bool UTerAssetManager::ShouldLogAssetLoads()
{
	static const bool bLogAssetLoads = FParse::Param(FCommandLine::Get(), TEXT("LogAssetLoads"));
	return bLogAssetLoads;
}

void UTerAssetManager::AddLoadedAsset(const UObject* Asset)
{
	if (ensure(Asset))
	{
		FScopeLock Lock(&LoadedAssetsCritical);
		LoadedAssets.Add(Asset);
	}
}

void UTerAssetManager::DumpLoadedAssets()
{
	UTerAssetManager& AssetManager = Get();
	FScopeLock Lock(&AssetManager.LoadedAssetsCritical);

	UE_LOG(LogTemp, Log, TEXT("========== Start Ter Loaded Asset Dump =========="));
	for (const UObject* LoadedAsset : AssetManager.LoadedAssets)
	{
		UE_LOG(LogTemp, Log, TEXT("  %s"), *GetNameSafe(LoadedAsset));
	}
	UE_LOG(LogTemp, Log, TEXT("... %d assets retained"), AssetManager.LoadedAssets.Num());
	UE_LOG(LogTemp, Log, TEXT("========== Finish Ter Loaded Asset Dump =========="));
}

void UTerAssetManager::StartInitialLoading()
{
	Super::StartInitialLoading();

	if (IsRunningCommandlet() || IsRunningDedicatedServer())
	{
		return;
	}

	TRACE_CPUPROFILER_EVENT_SCOPE(TerAssetManager_PreloadRuntimeSettings);
	const double StartTime = FPlatformTime::Seconds();
	const UTerGameUserSettings* AudioSettings = GetDefault<UTerGameUserSettings>();
	TArray<FSoftObjectPath> Paths;
	for (const FSoftObjectPath& Path : {
		AudioSettings->UserSoundMix.ToSoftObjectPath(),
		AudioSettings->MasterSoundClass.ToSoftObjectPath(),
		AudioSettings->MusicSoundClass.ToSoftObjectPath(),
		AudioSettings->EffectsSoundClass.ToSoftObjectPath(),
		AudioSettings->AmbientSoundClass.ToSoftObjectPath(),
		GetDefault<UTerGameplayAudioSettings>()->AudioMixData.ToSoftObjectPath(),
		UTerUIStyleSettings::Get().UISoundClass.ToSoftObjectPath(),
		AudioSettings->DialogueSoundClass.ToSoftObjectPath() })
	{
		if (Path.IsValid())
		{
			Paths.AddUnique(Path);
		}
	}

	const int32 RuntimeSettingsPathCount = Paths.Num();
	const double MPCStartTime = FPlatformTime::Seconds();

	// Retain MPCs to work around the suspected Nanite stale uniform buffer crash (Docs/AI/Claude/2026-12-10-diagnosis-packaged-nanite-material-ub-crash.md).
	IAssetRegistry& AssetRegistry = GetAssetRegistry();
#if WITH_EDITOR
	if (AssetRegistry.IsSearchAllAssets())
	{
		AssetRegistry.WaitForCompletion();
	}
	else
	{
		AssetRegistry.SearchAllAssets(true);
	}
#endif

	TArray<FAssetData> MPCAssets;
	AssetRegistry.GetAssetsByClass(UMaterialParameterCollection::StaticClass()->GetClassPathName(), MPCAssets);
	Paths.Reserve(RuntimeSettingsPathCount + MPCAssets.Num());
	for (const FAssetData& MPCAsset : MPCAssets)
	{
		Paths.Add(MPCAsset.GetSoftObjectPath());
	}

	// This wait belongs to engine startup, before camera and world audio initialization.
	// Runtime consumers only resolve these fixed settings; the existing cache keeps them resident.
	const TSharedPtr<FStreamableHandle> Handle = GetStreamableManager().RequestSyncLoad(Paths);
	for (const FSoftObjectPath& Path : MakeArrayView(Paths).Left(RuntimeSettingsPathCount))
	{
		if (UObject* Asset = Path.ResolveObject())
		{
			AddLoadedAsset(Asset);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("Runtime settings preload failed: %s"), *Path.ToString());
		}
	}
	UE_LOG(
		LogTemp, Display, TEXT("Runtime settings preload (%d assets) took %.3f seconds with shared MPC batch"),
		RuntimeSettingsPathCount, FPlatformTime::Seconds() - StartTime);

	int32 LoadedMPCCount = 0;
	for (const FSoftObjectPath& Path : MakeArrayView(Paths).RightChop(RuntimeSettingsPathCount))
	{
		if (const UMaterialParameterCollection* MPC = Cast<UMaterialParameterCollection>(Path.ResolveObject()))
		{
			AddLoadedAsset(MPC);
			++LoadedMPCCount;
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("MPC preload failed: %s"), *Path.ToString());
		}
	}
	UE_LOG(
		LogTemp, Display, TEXT("MPC preload (%d/%d assets) took %.3f seconds with shared startup batch"),
		LoadedMPCCount, MPCAssets.Num(), FPlatformTime::Seconds() - MPCStartTime);

	PreloadItemGradeStyleSet();
}

#if WITH_EDITOR
void UTerAssetManager::ModifyCook(TConstArrayView<const ITargetPlatform*> TargetPlatforms, TArray<FName>& PackagesToCook,
	TArray<FName>& PackagesToNeverCook)
{
	Super::ModifyCook(TargetPlatforms, PackagesToCook, PackagesToNeverCook);

	const FSoftObjectPath& MixPath = GetDefault<UTerGameplayAudioSettings>()->AudioMixData.ToSoftObjectPath();
	if (!MixPath.IsNull())
	{
		PackagesToCook.AddUnique(MixPath.GetLongPackageFName());
	}
}
#endif

void UTerAssetManager::PreloadItemGradeStyleSet()
{
	const FSoftObjectPath StyleSetPath = GetDefault<UTerItemGradeSettings>()->StyleSet.ToSoftObjectPath();
	if (StyleSetPath.IsNull())
	{
		return;
	}

	ItemGradeStyleSetLoadHandle = GetStreamableManager().RequestAsyncLoad(
		StyleSetPath,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleItemGradeStyleSetLoaded, StyleSetPath));
	if (!ItemGradeStyleSetLoadHandle.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("Could not request item grade style set preload: %s."), *StyleSetPath.ToString());
	}
}

void UTerAssetManager::HandleItemGradeStyleSetLoaded(FSoftObjectPath StyleSetPath)
{
	const UTerItemGradeStyleSet* StyleSet = Cast<UTerItemGradeStyleSet>(StyleSetPath.ResolveObject());
	if (StyleSet)
	{
		AddLoadedAsset(StyleSet);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("Item grade style set preload failed: %s."), *StyleSetPath.ToString());
	}

	ItemGradeStyleSetLoadHandle.Reset();
}
