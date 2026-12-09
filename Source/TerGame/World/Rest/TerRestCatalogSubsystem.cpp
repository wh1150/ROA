#include "World/Rest/TerRestCatalogSubsystem.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "World/Rest/TerRestCatalog.h"
#include "World/Rest/TerRestCatalogSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerRestCatalog, Log, All);

void UTerRestCatalogSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	bCatalogReady = false;
	const FSoftObjectPath Path = GetDefault<UTerRestCatalogSettings>()->Catalog.ToSoftObjectPath();
	if (Path.IsNull())
	{
		UE_LOG(LogTerRestCatalog, Warning, TEXT("Rest catalog is not configured; continuing with an empty catalog."));
		bCatalogReady = true;
		return;
	}

	LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		Path, FStreamableDelegate::CreateUObject(this, &ThisClass::HandleCatalogLoaded, Path));
	if (!LoadHandle.IsValid())
	{
		UE_LOG(LogTerRestCatalog, Warning, TEXT("Could not request rest catalog %s; continuing with an empty catalog."), *Path.ToString());
		bCatalogReady = true;
	}
}

void UTerRestCatalogSubsystem::HandleCatalogLoaded(FSoftObjectPath CatalogPath)
{
	LoadedCatalog = Cast<UTerRestCatalog>(CatalogPath.ResolveObject());
	if (!LoadedCatalog)
	{
		UE_LOG(LogTerRestCatalog, Warning, TEXT("Rest catalog failed to load; continuing with an empty catalog."));
	}
	bCatalogReady = true;
	CatalogReady.Broadcast();
	CatalogReady.Clear();
}

void UTerRestCatalogSubsystem::Deinitialize()
{
	CatalogReady.Clear();
	if (LoadHandle.IsValid())
	{
		LoadHandle->CancelHandle();
		LoadHandle.Reset();
	}
	LoadedCatalog = nullptr;
	bCatalogReady = false;
	Super::Deinitialize();
}

bool UTerRestCatalogSubsystem::IsCatalogReady() const
{
	return bCatalogReady;
}

void UTerRestCatalogSubsystem::CallOrRegister_OnCatalogReady(FSimpleMulticastDelegate::FDelegate Delegate)
{
	if (bCatalogReady)
	{
		Delegate.ExecuteIfBound();
		return;
	}
	CatalogReady.Add(MoveTemp(Delegate));
}

const FTerRestCatalogEntry* UTerRestCatalogSubsystem::FindRest(const FGuid& RestId) const
{
	return LoadedCatalog ? LoadedCatalog->FindEntry(RestId) : nullptr;
}

const FTerRestCatalogEntry* UTerRestCatalogSubsystem::FindRestByTag(const FGameplayTag& Tag) const
{
	if (!bCatalogReady || !LoadedCatalog)
	{
		return nullptr;
	}

	return LoadedCatalog->FindEntryByTag(Tag);
}

const UTerRestCatalog* UTerRestCatalogSubsystem::GetCatalog() const
{
	return LoadedCatalog;
}
