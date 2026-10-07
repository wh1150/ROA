#include "NKMLocalizationSubsystem.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Internationalization/StringTable.h"
#include "Modules/ModuleManager.h"
#include "NKMLocalizationSettings.h"
#include "NKMTextRef.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(NKMLocalizationSubsystem)

DEFINE_LOG_CATEGORY_STATIC(LogNKMLocalizationRuntime, Log, All);

void UNKMLocalizationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	auto& Registry = FAssetRegistryModule::GetRegistry();
#if WITH_EDITOR
	// Editor -game may create the GameInstance before the initial search is even queued.
	if (!Registry.IsSearchAllAssets()) { Registry.SearchAllAssets(false); }
#endif
	if (Registry.IsLoadingAssets())
	{
		RegistryReadyHandle = Registry.OnFilesLoaded().AddUObject(this, &ThisClass::BeginTableLoad);
		UE_LOG(LogNKMLocalizationRuntime, Display, TEXT("Waiting for Asset Registry before discovering String Tables."));
		return;
	}
	BeginTableLoad();
}

void UNKMLocalizationSubsystem::BeginTableLoad()
{
	if (RegistryReadyHandle.IsValid())
	{
		FAssetRegistryModule::GetRegistry().OnFilesLoaded().Remove(RegistryReadyHandle);
		RegistryReadyHandle.Reset();
	}
	FARFilter Filter;
	Filter.PackagePaths.Add(*GetDefault<UNKMLocalizationSettings>()->GetNormalizedStringTableAssetRoot());
	Filter.ClassPaths.Add(UStringTable::StaticClass()->GetClassPathName());
	Filter.bRecursivePaths = true;

	TArray<FAssetData> Assets;
	FAssetRegistryModule::GetRegistry().GetAssets(Filter, Assets);
	RequestedTablePaths.Reserve(Assets.Num());
	for (const FAssetData& Asset : Assets)
	{
		RequestedTablePaths.AddUnique(Asset.GetSoftObjectPath());
	}
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	for (const FNKMStringTableAliasOverride& Alias : Settings->TableAliasOverrides)
	{
		if (!Alias.TableAsset.IsNull()) { RequestedTablePaths.AddUnique(Alias.TableAsset); }
	}
	for (const FNKMTextBindingProfile& Profile : Settings->TextBindingProfiles)
	{
		// A key-template-only profile does not declare a published runtime asset.
		if (Profile.bAllowUnpublishedSource || Profile.AuthoringSourceFile.IsEmpty()) { continue; }
		FName TableId;
		if (FNKMTextRef::ResolveTableId(Profile.TableId, TableId)) { RequestedTablePaths.AddUnique(FSoftObjectPath(TableId.ToString())); }
		else
		{
			++FailedTableCount;
			UE_LOG(LogNKMLocalizationRuntime, Error, TEXT("Cannot resolve required String Table for profile '%s'."), *Profile.ProfileName.ToString());
		}
	}

	UE_LOG(LogNKMLocalizationRuntime, Display, TEXT("Discovered %d runtime String Tables."), RequestedTablePaths.Num());
	if (RequestedTablePaths.IsEmpty())
	{
		CompleteLoad(FailedTableCount);
		return;
	}

	LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		RequestedTablePaths,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleTablesLoaded));
	if (!LoadHandle.IsValid())
	{
		CompleteLoad(FailedTableCount + RequestedTablePaths.Num());
	}
}

void UNKMLocalizationSubsystem::Deinitialize()
{
	if (RegistryReadyHandle.IsValid())
	{
		FAssetRegistryModule::GetRegistry().OnFilesLoaded().Remove(RegistryReadyHandle);
		RegistryReadyHandle.Reset();
	}
	if (LoadHandle.IsValid() && LoadHandle->IsActive())
	{
		LoadHandle->CancelHandle();
	}
	LoadHandle.Reset();
	RequestedTablePaths.Reset();
	LoadedTables.Reset();
	bLoadComplete = false;
	FailedTableCount = 0;
	Super::Deinitialize();
}

void UNKMLocalizationSubsystem::HandleTablesLoaded()
{
	int32 FailedCount = FailedTableCount;
	for (const FSoftObjectPath& Path : RequestedTablePaths)
	{
		if (UStringTable* Table = Cast<UStringTable>(Path.ResolveObject()))
		{
			LoadedTables.Add(Table);
		}
		else
		{
			++FailedCount;
			UE_LOG(LogNKMLocalizationRuntime, Error, TEXT("Failed to preload String Table '%s'."), *Path.ToString());
		}
	}
	CompleteLoad(FailedCount);
}

void UNKMLocalizationSubsystem::CompleteLoad(const int32 InFailedTableCount)
{
	FailedTableCount = InFailedTableCount;
	bLoadComplete = true;
	OnStringTablesReady.Broadcast();
	OnStringTablesReadyNative.Broadcast();
}
