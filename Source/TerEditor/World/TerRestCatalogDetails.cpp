#include "TerRestCatalogDetails.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SceneComponent.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Editor.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/World.h"
#include "Interaction/Action/TerInteractionAction_Rest.h"
#include "Interaction/TerInteractableActor.h"
#include "IPropertyUtilities.h"
#include "LevelUtils.h"
#include "Logging/MessageLog.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "ScopedTransaction.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/Input/SButton.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Rest/TerRestCatalog.h"
#include "WorldPartition/WorldPartitionActorDescUtils.h"

namespace TerRestCatalogDetailsPrivate
{
	const FName LogName(TEXT("TerRestCatalog"));
	const FName KindProperty(TEXT("Ter.RestCatalog.Kind"));

	struct FMapScan
	{
		TArray<FTerRestCatalogEntry> Entries;
		bool bComplete = true;
	};

	void Report(FMessageLog& Log, const FString& Message, bool bError = false)
	{
		if (bError)
		{
			Log.Error(FText::FromString(Message));
		}
		else
		{
			Log.Warning(FText::FromString(Message));
		}
	}

	void ScanPartitionedMap(IAssetRegistry& Registry, const FSoftObjectPath& MapPath,
		FMapScan& Scan, FMessageLog& Log)
	{
		TArray<FAssetData> Assets;
		const FString MapPackage = MapPath.GetLongPackageName();
		const UPackage* LoadedMapPackage = FindPackage(nullptr, *MapPackage);
		const TArray<FString> ExternalPaths = ULevel::GetExternalActorsPaths(MapPackage);
		bool bSourceDirty = LoadedMapPackage && LoadedMapPackage->IsDirty();
		if (!bSourceDirty)
		{
			for (TObjectIterator<UPackage> It; It; ++It)
			{
				if (!It->IsDirty())
				{
					continue;
				}
				const FString PackageName = It->GetName();
				for (const FString& Path : ExternalPaths)
				{
					if (PackageName.StartsWith(Path + TEXT("/")))
					{
						bSourceDirty = true;
						break;
					}
				}
				if (bSourceDirty)
				{
					break;
				}
			}
		}
		if (bSourceDirty)
		{
			Report(Log, FString::Printf(TEXT("%s: source map has unsaved changes; save and regenerate. Using saved disk descriptors for this scan."), *MapPackage));
		}
		Registry.ScanPathsSynchronous(ExternalPaths, true);
		for (const FString& Path : ExternalPaths)
		{
			TArray<FAssetData> PathAssets;
			Registry.GetAssetsByPath(FName(*Path), PathAssets, true, true);
			Assets.Append(PathAssets);
		}

		TSet<FName> SeenPackages;
		int32 Unmarked = 0;
		int32 AttachedRests = 0;
		for (const FAssetData& Asset : Assets)
		{
			if (SeenPackages.Contains(Asset.PackageName))
			{
				continue;
			}
			SeenPackages.Add(Asset.PackageName);
			if (!FWorldPartitionActorDescUtils::IsValidActorDescriptorFromAssetData(Asset))
			{
				Scan.bComplete = false;
				Report(Log, FString::Printf(TEXT("%s: could not read actor descriptor %s; missing detection deferred."), *MapPackage, *Asset.PackageName.ToString()));
				continue;
			}

			UClass* NativeClass = FWorldPartitionActorDescUtils::GetActorNativeClassFromAssetData(Asset);
			if (!NativeClass || !NativeClass->IsChildOf(ATerInteractableActor::StaticClass()))
			{
				if (!NativeClass)
				{
					Scan.bComplete = false;
					Report(Log, FString::Printf(TEXT("%s: unknown native class in %s."), *MapPackage, *Asset.PackageName.ToString()));
				}
				continue;
			}

			const TUniquePtr<FWorldPartitionActorDesc> Desc = FWorldPartitionActorDescUtils::GetActorDescriptorFromAssetData(Asset);
			if (!Desc)
			{
				Scan.bComplete = false;
				Report(Log, FString::Printf(TEXT("%s: descriptor decode failed: %s."), *MapPackage, *Asset.PackageName.ToString()));
				continue;
			}

			FName Kind;
			if (!Desc->GetProperty(KindProperty, &Kind))
			{
				// Old interactable descriptors predate the default Other marker.
				// Keep confirmed results, but never infer removal from this incomplete inventory.
				Scan.bComplete = false;
				++Unmarked;
				continue;
			}
			if (Kind != FName(TEXT("Rest")))
			{
				continue;
			}
			if (Desc->GetParentActor().IsValid())
			{
				Scan.bComplete = false;
				++AttachedRests;
				continue;
			}

			FTerRestCatalogEntry& Entry = Scan.Entries.AddDefaulted_GetRef();
			Entry.RestId = Desc->GetGuid();
			Entry.Map = TSoftObjectPtr<UWorld>(MapPath);
			Entry.Location = Desc->GetActorTransformRelative().GetLocation();
		}
		if (AttachedRests > 0)
		{
			Report(Log, FString::Printf(TEXT("%s: %d rests have parent actors; world locations cannot be resolved from saved descriptors. Existing entries preserved; missing detection deferred."), *MapPackage, AttachedRests));
		}
		if (Unmarked > 0)
		{
			Report(Log, FString::Printf(TEXT("%s: %d interactable descriptors have old metadata with no rest marker. Resave all interactable external actor packages. Confirmed rests update; missing detection is deferred."), *MapPackage, Unmarked));
		}
	}

	void ScanLevelPackage(const FString& PackageName, const FSoftObjectPath& MapPath,
		const FTransform& Placement, bool bPersistent, TSet<FString>& ActivePackages,
		FMapScan& Scan, FMessageLog& Log)
	{
		if (ActivePackages.Contains(PackageName))
		{
			Scan.bComplete = false;
			Report(Log, FString::Printf(TEXT("%s: streaming-level cycle; map scan incomplete."), *PackageName));
			return;
		}
		ActivePackages.Add(PackageName);
		UPackage* Package = LoadPackage(nullptr, *PackageName, LOAD_None);
		TStrongObjectPtr<UWorld> World(Package ? UWorld::FindWorldInPackage(Package) : nullptr);
		if (!World.IsValid() || !World->PersistentLevel || Package->IsDirty() || World->IsPartitionedWorld())
		{
			Scan.bComplete = false;
			Report(Log, FString::Printf(TEXT("%s: could not read a saved non-WP level (missing, dirty, or unsupported nested WP). Existing entries preserved."), *PackageName));
			ActivePackages.Remove(PackageName);
			return;
		}

		ULevel* Level = World->PersistentLevel;
		FTransform AppliedTransform = FTransform::Identity;
		if (const ULevelStreaming* LoadedStreaming = FLevelUtils::FindStreamingLevel(Level);
			LoadedStreaming && Level->bAlreadyMovedActors)
		{
			AppliedTransform = LoadedStreaming->LevelTransform;
		}
		for (AActor* Candidate : Level->Actors)
		{
			const ATerInteractableActor* Actor = Cast<ATerInteractableActor>(Candidate);
			const UTerWorldProgressComponent* Progress = Actor ? Actor->FindComponentByClass<UTerWorldProgressComponent>() : nullptr;
			if (!Progress)
			{
				continue;
			}
			bool bIsRest = false;
			for (const UTerInteractionAction* Action : Actor->GetConfiguredInteractionActions())
			{
				if (IsValid(Action) && Action->IsA<UTerInteractionAction_Rest>())
				{
					bIsRest = true;
					break;
				}
			}
			if (!bIsRest)
			{
				continue;
			}
			if (USceneComponent* Root = Actor->GetRootComponent())
			{
				Root->UpdateComponentToWorld();
			}

			FTerRestCatalogEntry& Entry = Scan.Entries.AddDefaulted_GetRef();
			Entry.RestId = Progress->GetPersistentId();
			Entry.Map = TSoftObjectPtr<UWorld>(MapPath);
			if (!bPersistent)
			{
				Entry.LevelPackage = FName(*PackageName);
			}
			Entry.Location = Placement.TransformPosition(AppliedTransform.InverseTransformPosition(Actor->GetActorLocation()));
		}

		for (const ULevelStreaming* Streaming : World->GetStreamingLevels())
		{
			if (Streaming)
			{
				ScanLevelPackage(Streaming->GetWorldAssetPackageName(), MapPath,
					Streaming->LevelTransform * Placement, false, ActivePackages, Scan, Log);
			}
		}
		ActivePackages.Remove(PackageName);
	}

	void Regenerate(UTerRestCatalog& Catalog)
	{
		FMessageLog Log(LogName);
		Log.NewPage(NSLOCTEXT("TerRestCatalog", "GeneratePage", "Regenerate rest catalog"));
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FTerRestCatalogEntry> Found;
		TSet<FSoftObjectPath> VisitedMaps;
		TSet<FSoftObjectPath> IncompleteMaps;
		TSet<FGuid> DuplicateIds;
		TSet<FGuid> SeenIds;

		for (const TSoftObjectPtr<UWorld>& SourceMap : Catalog.SourceMaps)
		{
			const FSoftObjectPath MapPath = SourceMap.ToSoftObjectPath();
			if (VisitedMaps.Contains(MapPath))
			{
				continue;
			}
			VisitedMaps.Add(MapPath);
			FMapScan Scan;
			const FString MapPackage = MapPath.GetLongPackageName();
			if (!MapPath.IsValid() || !FPackageName::DoesPackageExist(MapPackage))
			{
				IncompleteMaps.Add(MapPath);
				Report(Log, FString::Printf(TEXT("Unreadable source map: %s. Existing entries preserved."), *MapPath.ToString()));
				continue;
			}

			TArray<FString> MapFiles;
			MapFiles.Add(FPackageName::LongPackageNameToFilename(MapPackage, FPackageName::GetMapPackageExtension()));
			Registry.ScanFilesSynchronous(MapFiles, true);
			const FAssetData MapAsset = Registry.GetAssetByObjectPath(MapPath, true);
			FString IsPartitioned;
			if (!MapAsset.IsValid())
			{
				IncompleteMaps.Add(MapPath);
				Report(Log, FString::Printf(TEXT("Unreadable map registry data: %s."), *MapPackage));
				continue;
			}
			if (MapAsset.GetTagValue(FName(TEXT("LevelIsPartitioned")), IsPartitioned) && IsPartitioned == TEXT("1"))
			{
				ScanPartitionedMap(Registry, MapPath, Scan, Log);
			}
			else
			{
				TSet<FString> ActivePackages;
				ScanLevelPackage(MapPackage, MapPath, FTransform::Identity, true, ActivePackages, Scan, Log);
				if (!Scan.bComplete)
				{
					// A failed sublevel invalidates this map's generated positions as a unit.
					Scan.Entries.Reset();
				}
			}
			if (!Scan.bComplete)
			{
				IncompleteMaps.Add(MapPath);
			}
			Log.Info(FText::FromString(FString::Printf(TEXT("%s: %d confirmed rests; %s."),
				*MapPackage, Scan.Entries.Num(), Scan.bComplete ? TEXT("complete") : TEXT("partial/unreadable; missing detection deferred"))));
			Found.Append(Scan.Entries);
		}

		for (const FTerRestCatalogEntry& Entry : Found)
		{
			if (!Entry.RestId.IsValid() || SeenIds.Contains(Entry.RestId))
			{
				DuplicateIds.Add(Entry.RestId);
				Report(Log, FString::Printf(TEXT("Duplicate or invalid source GUID %s in %s: this GUID will not be changed."),
					*Entry.RestId.ToString(), *Entry.Map.ToString()), true);
			}
			SeenIds.Add(Entry.RestId);
		}
		SeenIds.Reset();
		for (const FTerRestCatalogEntry& Entry : Catalog.Entries)
		{
			if (SeenIds.Contains(Entry.RestId))
			{
				DuplicateIds.Add(Entry.RestId);
				Report(Log, FString::Printf(TEXT("Duplicate catalog GUID %s: entries preserved."), *Entry.RestId.ToString()), true);
			}
			SeenIds.Add(Entry.RestId);
		}

		TArray<FTerRestCatalogEntry> RegeneratedEntries = Catalog.Entries;
		int32 Added = 0;
		int32 Updated = 0;
		int32 Missing = 0;
		TSet<FGuid> AppliedIds;
		for (const FTerRestCatalogEntry& Entry : Found)
		{
			if (DuplicateIds.Contains(Entry.RestId))
			{
				continue;
			}
			FTerRestCatalogEntry* Existing = RegeneratedEntries.FindByPredicate([&Entry](const FTerRestCatalogEntry& Item)
			{
				return Item.RestId == Entry.RestId;
			});
			if (Existing && Existing->Map != Entry.Map && IncompleteMaps.Contains(Existing->Map.ToSoftObjectPath()))
			{
				Report(Log, FString::Printf(TEXT("GUID %s: previous source map unreadable; cross-map update deferred."), *Entry.RestId.ToString()));
				continue;
			}
			if (Existing)
			{
				if (Existing->Map != Entry.Map || Existing->LevelPackage != Entry.LevelPackage
					|| Existing->Location != Entry.Location || Existing->bMissingFromSource)
				{
					Existing->Map = Entry.Map;
					Existing->LevelPackage = Entry.LevelPackage;
					Existing->Location = Entry.Location;
					Existing->bMissingFromSource = false;
					++Updated;
				}
			}
			else
			{
				RegeneratedEntries.Add(Entry);
				++Added;
			}
			AppliedIds.Add(Entry.RestId);
		}
		for (FTerRestCatalogEntry& Entry : RegeneratedEntries)
		{
			if (!AppliedIds.Contains(Entry.RestId) && !DuplicateIds.Contains(Entry.RestId)
				&& !IncompleteMaps.Contains(Entry.Map.ToSoftObjectPath()) && !Entry.bMissingFromSource)
			{
				Entry.bMissingFromSource = true;
				++Missing;
			}
		}
		const bool bChanged = Added > 0 || Updated > 0 || Missing > 0;
		if (bChanged)
		{
			const FScopedTransaction Transaction(NSLOCTEXT("TerRestCatalog", "RegenerateTransaction", "Regenerate rest catalog"));
			Catalog.Modify();
			Catalog.Entries = MoveTemp(RegeneratedEntries);
			Catalog.MarkPackageDirty();
		}
		Log.Info(FText::FromString(FString::Printf(TEXT("Added %d, updated %d, newly missing %d, cleaned 0; incomplete maps %d. %s"),
			Added, Updated, Missing, IncompleteMaps.Num(),
			bChanged ? TEXT("Asset is dirty; save manually.") : TEXT("No generated values changed; asset was not modified."))));
		Log.Open(EMessageSeverity::Info, true);
	}

	void CleanMissing(UTerRestCatalog& Catalog)
	{
		TArray<FTerRestCatalogEntry> CleanedEntries = Catalog.Entries;
		int32 RemovedMissing = 0;
		int32 RemovedInvalid = 0;
		const int32 Removed = CleanedEntries.RemoveAll([&RemovedMissing, &RemovedInvalid](const FTerRestCatalogEntry& Entry)
		{
			if (!Entry.RestId.IsValid())
			{
				++RemovedInvalid;
				return true;
			}
			if (Entry.bMissingFromSource)
			{
				++RemovedMissing;
				return true;
			}
			return false;
		});
		if (Removed > 0)
		{
			const FScopedTransaction Transaction(NSLOCTEXT("TerRestCatalog", "CleanTransaction", "Clean missing rest catalog entries"));
			Catalog.Modify();
			Catalog.Entries = MoveTemp(CleanedEntries);
			Catalog.MarkPackageDirty();
		}
		FMessageLog Log(LogName);
		Log.Info(FText::FromString(FString::Printf(TEXT("Added 0, updated 0, newly missing 0, cleaned %d (missing %d, invalid GUID %d; invalid entries counted once). %s"),
			Removed, RemovedMissing, RemovedInvalid,
			Removed > 0 ? TEXT("Asset is dirty; save manually.") : TEXT("No entries to clean; asset was not modified."))));
		Log.Open(EMessageSeverity::Info, true);
	}
}

TSharedRef<IDetailCustomization> FTerRestCatalogDetails::MakeInstance()
{
	return MakeShared<FTerRestCatalogDetails>();
}

void FTerRestCatalogDetails::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	TArray<TWeakObjectPtr<UObject>> Objects;
	DetailBuilder.GetObjectsBeingCustomized(Objects);
	if (Objects.Num() != 1)
	{
		return;
	}
	const TWeakObjectPtr<UTerRestCatalog> Catalog(Cast<UTerRestCatalog>(Objects[0].Get()));
	const TSharedRef<IPropertyUtilities> Utilities = DetailBuilder.GetPropertyUtilities();
	IDetailCategoryBuilder& Category = DetailBuilder.EditCategory(TEXT("Rest Catalog"));
	Category.AddCustomRow(NSLOCTEXT("TerRestCatalog", "Regenerate", "원본 맵에서 다시 생성"))
	.WholeRowContent()
	[
		SNew(SButton)
		.Text(NSLOCTEXT("TerRestCatalog", "Regenerate", "원본 맵에서 다시 생성"))
		.IsEnabled_Lambda([Catalog]()
		{
			return Catalog.IsValid() && GEditor && !GEditor->PlayWorld;
		})
		.OnClicked_Lambda([Catalog, Utilities]()
		{
			if (Catalog.IsValid() && GEditor && !GEditor->PlayWorld)
			{
				TerRestCatalogDetailsPrivate::Regenerate(*Catalog.Get());
				Utilities->RequestForceRefresh();
			}
			return FReply::Handled();
		})
	];
	Category.AddCustomRow(NSLOCTEXT("TerRestCatalog", "Clean", "사라진 항목 정리"))
	.WholeRowContent()
	[
		SNew(SButton)
		.Text(NSLOCTEXT("TerRestCatalog", "Clean", "사라진 항목 정리"))
		.IsEnabled_Lambda([Catalog]()
		{
			return Catalog.IsValid() && GEditor && !GEditor->PlayWorld;
		})
		.OnClicked_Lambda([Catalog, Utilities]()
		{
			if (Catalog.IsValid() && GEditor && !GEditor->PlayWorld)
			{
				TerRestCatalogDetailsPrivate::CleanMissing(*Catalog.Get());
				Utilities->RequestForceRefresh();
			}
			return FReply::Handled();
		})
	];
}
