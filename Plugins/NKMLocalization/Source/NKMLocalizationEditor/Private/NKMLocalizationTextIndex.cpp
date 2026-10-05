#include "NKMLocalizationTextIndex.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Misc/PackageName.h"
#include "UObject/MetaData.h"
#include "Engine/DataTable.h"
#include "Serialization/PropertyLocalizationDataGathering.h"
#include "Internationalization/TextNamespaceUtil.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Internationalization/Text.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationSourceReader.h"
#include "NKMLocalizationValidator.h"
#include "NKMTextRef.h"
#include "PortableObjectFormatDOM.h"
#include "PortableObjectPipeline.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FString MakeIdentity(const FString& Namespace, const FString& Key)
	{
		// Native FText identities are case-sensitive and may themselves contain separators.
		return FString::Printf(TEXT("%d:%s%s"), Namespace.Len(), *Namespace, *Key);
	}

	bool HasSameIndexedFormatArguments(const FString& Source, const FString& Translation)
	{
		const FTextFormat SourceFormat = FTextFormat::FromString(Source);
		const FTextFormat TranslationFormat = FTextFormat::FromString(Translation);
		if (!SourceFormat.IsValid() || !TranslationFormat.IsValid())
		{
			return false;
		}

		TArray<FString> SourceArguments;
		TArray<FString> TranslationArguments;
		SourceFormat.GetFormatArgumentNames(SourceArguments);
		TranslationFormat.GetFormatArgumentNames(TranslationArguments);
		SourceArguments.Sort(FLocKeySortedMapLess());
		TranslationArguments.Sort(FLocKeySortedMapLess());
		if (SourceArguments.Num() != TranslationArguments.Num()) { return false; }
		for (int32 Index = 0; Index < SourceArguments.Num(); ++Index)
		{
			if (!SourceArguments[Index].Equals(TranslationArguments[Index], ESearchCase::CaseSensitive)) { return false; }
		}
		return true;
	}

	bool IsValidIndexedTranslation(const FNKMLocalizationIndexedText& Entry, const FString& Translation, const FString& Culture)
	{
		if (!HasSameIndexedFormatArguments(Entry.SourceString, Translation)) { return false; }
		FNKMTextArgumentTypes Types;
		FNKMTextFormatValidator::InferArgumentTypes(Entry.SourceString, Types);
		TArray<FString> Errors, Warnings;
		FNKMTextFormatValidator::ReadArgumentTypes(Entry.MetaData, Types, Errors);
		return FNKMTextFormatValidator::Validate(Translation, Culture, Types, Errors, Warnings);
	}

	FNKMLocalizationIndexedTranslation& FindOrAddTranslation(
		FNKMLocalizationIndexedText& Entry,
		const FString& Culture,
		const FString& NativeCulture)
	{
		if (FNKMLocalizationIndexedTranslation* Existing = Entry.Translations.FindByPredicate(
			[&Culture](const FNKMLocalizationIndexedTranslation& Value) { return Value.Culture == Culture; }))
		{
			return *Existing;
		}

		FNKMLocalizationIndexedTranslation& Added = Entry.Translations.AddDefaulted_GetRef();
		Added.Culture = Culture;
		Added.State = Culture == NativeCulture
			? ENKMLocalizationTranslationState::Native
			: ENKMLocalizationTranslationState::NotGenerated;
		if (Added.State == ENKMLocalizationTranslationState::Native)
		{
			Added.Translation = Entry.SourceString;
		}
		return Added;
	}

	void RebuildSummaries(FNKMLocalizationTextIndex& Index)
	{
		Index.CultureSummaries.Reset();
		for (const FString& Culture : GetDefault<UNKMLocalizationSettings>()->SupportedCultures)
		{
			FNKMLocalizationCultureSummary& Summary = Index.CultureSummaries.AddDefaulted_GetRef();
			Summary.Culture = Culture;
			for (FNKMLocalizationIndexedText& Entry : Index.Entries)
			{
				const ENKMLocalizationTranslationState State = FindOrAddTranslation(Entry, Culture, Index.NativeCulture).State;
				++Summary.Total;
				switch (State)
				{
				case ENKMLocalizationTranslationState::Native: ++Summary.Native; break;
				case ENKMLocalizationTranslationState::NotGenerated: ++Summary.NotGenerated; break;
				case ENKMLocalizationTranslationState::Missing: ++Summary.Missing; break;
				case ENKMLocalizationTranslationState::Translated: ++Summary.Translated; break;
				case ENKMLocalizationTranslationState::Stale: ++Summary.Stale; break;
				case ENKMLocalizationTranslationState::Invalid: ++Summary.Invalid; break;
				}
			}
		}
	}

	bool SaveTextIndexJsonAtomically(const FString& Path, const FString& Json)
	{
		if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true))
		{
			return false;
		}
		const FString TemporaryPath = Path + TEXT(".tmp");
		if (!FFileHelper::SaveStringToFile(Json, *TemporaryPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			return false;
		}
		if (!IFileManager::Get().Move(*Path, *TemporaryPath, true, true, false, true))
		{
			IFileManager::Get().Delete(*TemporaryPath, false, true);
			return false;
		}
		return true;
	}
}

void FNKMLocalizationTextIndexBuilder::DiscoverSourceFiles(
	const FString& RootPath,
	TArray<FString>& OutSourceFiles)
{
	OutSourceFiles.Reset();
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	if (PlatformFile.DirectoryExists(*RootPath))
	{
		PlatformFile.IterateDirectoryRecursively(
			*RootPath,
			[&OutSourceFiles](const TCHAR* FilenameOrDirectory, const bool bIsDirectory)
			{
				if (!bIsDirectory)
				{
					const FString Extension = FPaths::GetExtension(FilenameOrDirectory, false);
					if (Extension.Equals(TEXT("json"), ESearchCase::IgnoreCase)
						|| Extension.Equals(TEXT("csv"), ESearchCase::IgnoreCase))
					{
						OutSourceFiles.Add(FilenameOrDirectory);
					}
				}
				return true;
			});
	}
	OutSourceFiles.Sort();
}

bool FNKMLocalizationTextIndexBuilder::LoadSourceDocuments(
	TArray<FNKMLocalizationIndexedDocument>& Documents, FNKMLocalizationResult& Result,
	const FString& ReplacementPath, const FNKMLocalizationDocument* Replacement)
{
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	const FString SourceRoot = FPaths::ConvertRelativePathToFull(
		FPaths::ProjectDir() / Settings->GetNormalizedAuthoringSourceRoot());
	TArray<FString> SourceFiles;
	DiscoverSourceFiles(SourceRoot, SourceFiles);

	Documents.Reset();
	for (FString& SourceFile : SourceFiles) { SourceFile = FPaths::ConvertRelativePathToFull(SourceFile); }
	const FString AbsoluteReplacement = Replacement ? FPaths::ConvertRelativePathToFull(ReplacementPath) : FString();
	if (Replacement && !SourceFiles.ContainsByPredicate([&](const FString& Path) { return FPaths::IsSamePath(Path, AbsoluteReplacement); }))
	{ SourceFiles.Add(AbsoluteReplacement); }
	SourceFiles.Sort();
	for (const FString& SourceFile : SourceFiles)
	{
		FNKMLocalizationSourceContext Context;
		Context.Target = Settings->LocalizationTargetName;
		Context.NativeCulture = Settings->NativeCulture;
		FString RelativePath = SourceFile;
		FPaths::MakePathRelativeTo(RelativePath, *(SourceRoot + TEXT("/")));
		for (const FNKMTextBindingProfile& Profile : Settings->TextBindingProfiles)
		{
			if (FPaths::IsSamePath(RelativePath, Profile.AuthoringSourceFile))
			{
				Context.TableId = Profile.TableId.ToString();
				Context.AssetPath = Settings->MakeConventionalTablePackagePath(Profile.TableId);
				break;
			}
		}

		FNKMLocalizationIndexedDocument& IndexedDocument = Documents.AddDefaulted_GetRef();
		IndexedDocument.SourcePath = SourceFile;
		const bool bLoaded = Replacement && FPaths::IsSamePath(SourceFile, AbsoluteReplacement)
			? (IndexedDocument.Document = *Replacement, true)
			: FNKMLocalizationSourceReader::LoadFile(SourceFile, Context, IndexedDocument.Document, Result);
		if (!bLoaded || !FNKMLocalizationValidator::Validate(IndexedDocument.Document, Result))
		{
			Result.AddError(
				TEXT("NKMLOC-INDEX-SOURCE"),
				FString::Printf(TEXT("Authoring source could not be indexed: %s"), *SourceFile));
		}
	}
	return !Result.HasErrors();
}

bool FNKMLocalizationTextIndexBuilder::MergeRegisteredSource(const FString& SourcePath,
	const FNKMLocalizationDocument& Document, FNKMLocalizationDocument& Merged, FNKMLocalizationResult& Result)
{
	TArray<FNKMLocalizationIndexedDocument> Documents;
	if (!LoadSourceDocuments(Documents, Result, SourcePath, &Document)) { return false; }
	FNKMLocalizationTextIndex Index;
	if (!BuildFromDocuments(Documents, Index, Result)) { return false; }
	Merged = MakeMergedSourceDocument(Index);
	Merged.Tables.RemoveAll([&](const auto& Table)
	{ return !Document.Tables.ContainsByPredicate([&](const auto& Changed) { return FPaths::IsSamePath(Changed.AssetPath, Table.AssetPath); }); });
	return !Merged.Tables.IsEmpty() && FNKMLocalizationValidator::Validate(Merged, Result);
}

bool FNKMLocalizationTextIndexBuilder::Build(FNKMLocalizationTextIndex& OutIndex, FNKMLocalizationResult& Result)
{
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	TArray<FNKMLocalizationIndexedDocument> Documents;
	if (!LoadSourceDocuments(Documents, Result)) { return false; }

	if (Result.HasErrors() || !BuildFromDocuments(Documents, OutIndex, Result))
	{
		return false;
	}
	FARFilter Filter;
	Filter.PackagePaths.Add(*Settings->GetNormalizedStringTableAssetRoot());
	for (const auto& Alias : Settings->TableAliasOverrides)
	{
		if (!Alias.TableAsset.IsNull()) { Filter.PackagePaths.AddUnique(*FPackageName::GetLongPackagePath(Alias.TableAsset.GetLongPackageName())); }
	}
	Filter.ClassPaths.Add(UStringTable::StaticClass()->GetClassPathName());
	Filter.bRecursivePaths = true;
	TArray<FAssetData> Assets;
	auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	TArray<FString> StringTableRoots;
	for (const FName Path : Filter.PackagePaths) { StringTableRoots.Add(Path.ToString()); }
	Registry.ScanPathsSynchronous(StringTableRoots, true);
	Registry.GetAssets(Filter, Assets);
	for (const auto& Asset : Assets)
	{
		const FString Package = Asset.PackageName.ToString();
		bool bManaged = false;
		for (const auto& Document : Documents)
		{
			bManaged |= Document.Document.Tables.ContainsByPredicate([&](const auto& Table) { return Table.AssetPath == Package; });
		}
		if (bManaged && !FPackageName::DoesPackageExist(Package)) { continue; }
		UStringTable* TableAsset = Cast<UStringTable>(Asset.GetAsset());
		if (!TableAsset) { Result.AddError(TEXT("NKMLOC-INDEX-ASSET"), TEXT("Cannot load String Table: ") + Package); continue; }
		const FString Owners = TableAsset->GetPackage()->GetMetaData().GetValue(TableAsset, TEXT("NKM.Localization.SourceFiles"));
		if (!Owners.IsEmpty())
		{
			TArray<FString> ExpectedSources;
			Owners.ParseIntoArrayLines(ExpectedSources, true);
			for (const FString& Owner : ExpectedSources)
			{
				const FString ExpectedPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Owner);
				if (!Documents.ContainsByPredicate([&](const auto& Document)
					{ return FPaths::IsSamePath(Document.SourcePath, ExpectedPath)
						&& Document.Document.Tables.ContainsByPredicate([&](const auto& Table) { return Table.AssetPath == Package; }); }))
				{
					Result.AddError(TEXT("NKMLOC-INDEX-OWNER-MISSING"), TEXT("Generated table source is not loaded. Restore the source or correct the registered source path: ") + Package + TEXT("\nExpected: ") + ExpectedPath);
				}
			}
			continue;
		}
		if (bManaged) { continue; }
		FNKMLocalizationTable Table;
		Table.Id = TableAsset->GetStringTable()->GetNamespace();
		Table.AssetPath = Package;
		TableAsset->GetStringTable()->EnumerateSourceStrings([&](const FString& Key, const FString& Source)
		{ Table.Entries.Add({Key, Source, {}}); return true; });
		AddStringTable(Table, OutIndex, Result);
	}
	if (Result.HasErrors()) { return false; }
	FARFilter DataFilter;
	for (const FDirectoryPath& Directory : Settings->DataTableAssetRoots)
	{
		FString Root = Directory.Path.TrimStartAndEnd().Replace(TEXT("\\"), TEXT("/"));
		while (Root.EndsWith(TEXT("/"))) { Root.LeftChopInline(1); }
		if (Root.IsEmpty()) { continue; }
		if (!Root.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidLongPackageName(Root))
		{
			Result.AddError(TEXT("NKMLOC-INDEX-DATATABLE-PATH"), TEXT("Invalid DataTable asset folder: ") + Root);
			return false;
		}
		DataFilter.PackagePaths.AddUnique(*Root);
	}
	if (!DataFilter.PackagePaths.IsEmpty())
	{
		DataFilter.ClassPaths.Add(UDataTable::StaticClass()->GetClassPathName());
		DataFilter.bRecursivePaths = true;
		DataFilter.bRecursiveClasses = true;
		TArray<FString> ScanRoots;
		for (FName Root : DataFilter.PackagePaths) { ScanRoots.Add(Root.ToString()); }
		Registry.ScanPathsSynchronous(ScanRoots, true);
		TArray<FAssetData> DataAssets;
		Registry.GetAssets(DataFilter, DataAssets);
		DataAssets.Sort([](const auto& A, const auto& B) { return A.PackageName.LexicalLess(B.PackageName); });
		for (const FAssetData& Asset : DataAssets)
		{
			const UDataTable* Table = Cast<UDataTable>(Asset.GetAsset());
			if (!Table) { Result.AddError(TEXT("NKMLOC-INDEX-DATATABLE"), TEXT("Cannot load DataTable: ") + Asset.GetObjectPathString()); continue; }
			AddDataTable(Table, OutIndex, Result);
		}
	}
	if (Result.HasErrors()) { return false; }

	const FString TargetRoot = FPaths::ConvertRelativePathToFull(
		FPaths::ProjectDir() / Settings->GetNormalizedLocalizationTargetRoot());
	for (const FString& Culture : Settings->SupportedCultures)
	{
		const FString POPath = TargetRoot / Culture / (Settings->LocalizationTargetName + TEXT(".po"));
		FString POText;
		if (!FFileHelper::LoadFileToString(POText, *POPath))
		{
			continue;
		}
		if (!ApplyPortableObjectString(Culture, POText, OutIndex, Result, false))
		{
			return false;
		}
	}

	OutIndex.Entries.Sort([](const FNKMLocalizationIndexedText& A, const FNKMLocalizationIndexedText& B)
	{
		return A.Namespace == B.Namespace ? A.Key < B.Key : A.Namespace < B.Namespace;
	});
	RebuildSummaries(OutIndex);
	return !Result.HasErrors();
}

bool FNKMLocalizationTextIndexBuilder::AddStringTable(const FNKMLocalizationTable& Table,
	FNKMLocalizationTextIndex& Index, FNKMLocalizationResult& Result)
{
	for (const auto& Entry : Table.Entries)
	{
		if (Index.Entries.ContainsByPredicate([&](const auto& Other)
			{ return MakeIdentity(Other.Namespace, Other.Key).Equals(MakeIdentity(Table.Id, Entry.Key), ESearchCase::CaseSensitive); }))
		{ Result.AddError(TEXT("NKMLOC-INDEX-OWNER-CONFLICT"), TEXT("Multiple tables own this text identity."), Table.Id, Entry.Key); continue; }
		FNKMLocalizationIndexedText& Added = Index.Entries.AddDefaulted_GetRef();
		Added.Namespace = Table.Id;
		Added.Key = Entry.Key;
		Added.SourceString = Entry.SourceString;
		Added.AssetPath = Table.AssetPath;
		Added.SourcePath = Table.AssetPath;
		Added.Origin = ENKMLocalizationTextOrigin::ManualStringTable;
		for (const FString& Culture : GetDefault<UNKMLocalizationSettings>()->SupportedCultures)
		{ FindOrAddTranslation(Added, Culture, Index.NativeCulture); }
	}
	RebuildSummaries(Index);
	return !Result.HasErrors();
}

bool FNKMLocalizationTextIndexBuilder::AddDataTable(const UDataTable* Table,
	FNKMLocalizationTextIndex& Index, FNKMLocalizationResult& Result)
{
	if (!Table || !Table->GetRowStruct()) { return false; }
	TArray<FGatherableTextData> Gathered;
	EPropertyLocalizationGathererResultFlags Flags = EPropertyLocalizationGathererResultFlags::Empty;
	FPropertyLocalizationDataGatherer Gatherer(Gathered, Table->GetPackage(), Flags);
	Gatherer.GatherLocalizationDataFromObjectWithCallbacks(Table, EPropertyLocalizationGathererTextFlags::None);
	if (EnumHasAnyFlags(Flags, EPropertyLocalizationGathererResultFlags::HasTextInitializedFromString))
	{
		Result.AddError(TEXT("NKMLOC-DATATABLE-UNSTABLE"), TEXT("DataTable contains raw FText without gatherable identities. Reimport through the standard CSV/Sheet importer and save: ") + Table->GetPathName());
	}
	for (const FGatherableTextData& Text : Gathered)
	{
		const FString Namespace = TextNamespaceUtil::StripPackageNamespace(Text.NamespaceName);
		for (const FTextSourceSiteContext& Site : Text.SourceSiteContexts)
		{
			if (Site.IsEditorOnly || Text.SourceData.SourceString.IsEmpty()) { continue; }
			const FString Identity = MakeIdentity(Namespace, Site.KeyName);
			auto* Existing = Index.Entries.FindByPredicate([&](const auto& Entry) { return MakeIdentity(Entry.Namespace, Entry.Key).Equals(Identity, ESearchCase::CaseSensitive); });
			if (Existing)
			{
				if (!Existing->SourceString.Equals(Text.SourceData.SourceString, ESearchCase::CaseSensitive))
				{ Result.AddError(TEXT("NKMLOC-DATATABLE-IDENTITY-CONFLICT"), TEXT("One FText identity has different sources: ") + Site.SiteDescription, Namespace, Site.KeyName); }
				continue;
			}
			FNKMLocalizationIndexedText& Entry = Index.Entries.AddDefaulted_GetRef();
			Entry.Namespace = Namespace;
			Entry.Key = Site.KeyName;
			Entry.SourceString = Text.SourceData.SourceString;
			Entry.Origin = ENKMLocalizationTextOrigin::DataTable;
			Entry.AssetPath = Table->GetOutermost()->GetName();
			Entry.SourcePath = Site.SiteDescription;
			Entry.MetaData.Add(TEXT("DataTable"), Table->GetPathName());
			for (const auto& Row : Table->GetRowMap())
			{
				const FString Prefix = Table->GetPathName() + TEXT(".") + Row.Key.ToString() + TEXT(".");
				if (Site.SiteDescription.StartsWith(Prefix))
				{
					Entry.MetaData.Add(TEXT("RowName"), Row.Key.ToString());
					Entry.MetaData.Add(TEXT("Field"), Site.SiteDescription.Mid(Prefix.Len()));
					const FString Field = Site.SiteDescription.Mid(Prefix.Len());
					if (Field.Contains(TEXT("[")))
					{ Result.AddWarning(TEXT("NKMLOC-DATATABLE-COLLECTION-KEY"), TEXT("Collection text identity may depend on element order. Use stable row fields for CSV-authored text: ") + Site.SiteDescription); }
					if (Index.Entries.ContainsByPredicate([&](const auto& Other)
						{ const FString* ID = Other.MetaData.Find(TEXT("RecordId")); const FString* OtherField = Other.MetaData.Find(TEXT("Field"));
						  return Other.Origin == ENKMLocalizationTextOrigin::NKMSource && ID && OtherField && *ID == Row.Key.ToString() && *OtherField == Field; }))
					{ Result.AddWarning(TEXT("NKMLOC-DATATABLE-DUAL-AUTHORING"), TEXT("A profile JSON also authors this record/field. Choose one source explicitly; nothing was migrated: ") + Site.SiteDescription); }
					break;
				}
			}
			for (const FString& Culture : GetDefault<UNKMLocalizationSettings>()->SupportedCultures)
			{ FindOrAddTranslation(Entry, Culture, Index.NativeCulture); }
		}
	}
	RebuildSummaries(Index);
	return !Result.HasErrors();
}

bool FNKMLocalizationTextIndexBuilder::BuildFromDocuments(
	const TArray<FNKMLocalizationIndexedDocument>& Documents,
	FNKMLocalizationTextIndex& OutIndex,
	FNKMLocalizationResult& Result)
{
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	OutIndex = {};
	OutIndex.Target = Settings->LocalizationTargetName;
	OutIndex.NativeCulture = Settings->NativeCulture;
	OutIndex.Documents = Documents;
	TMap<FString, FString, FDefaultSetAllocator, FLocKeyMapFuncs<FString>> IdentityOwners;
	TMap<FString, FString> TableAssets;
	TMap<FString, FString> CanonicalTableIds;

	for (const FNKMLocalizationIndexedDocument& IndexedDocument : Documents)
	{
		for (const FNKMLocalizationTable& Table : IndexedDocument.Document.Tables)
		{
			const FString FoldedTable = Table.Id.ToLower();
			if (const FString* CanonicalTableId = CanonicalTableIds.Find(FoldedTable))
			{
				if (!CanonicalTableId->Equals(Table.Id, ESearchCase::CaseSensitive))
				{
					Result.AddError(
						TEXT("NKMLOC-INDEX-TABLE-CASE"),
						FString::Printf(TEXT("Table id casing differs between '%s' and '%s'."), **CanonicalTableId, *Table.Id),
						Table.Id);
				}
			}
			else
			{
				CanonicalTableIds.Add(FoldedTable, Table.Id);
			}
			if (const FString* ExistingAsset = TableAssets.Find(FoldedTable))
			{
				if (!ExistingAsset->Equals(Table.AssetPath, ESearchCase::CaseSensitive))
				{
					Result.AddError(
						TEXT("NKMLOC-INDEX-TABLE-ASSET"),
						FString::Printf(TEXT("Table '%s' maps to both '%s' and '%s'."), *Table.Id, **ExistingAsset, *Table.AssetPath),
						Table.Id);
				}
			}
			else
			{
				TableAssets.Add(FoldedTable, Table.AssetPath);
			}

			for (const FNKMLocalizationEntry& Entry : Table.Entries)
			{
				const FString Identity = MakeIdentity(Table.Id, Entry.Key).ToLower();
				if (const FString* ExistingOwner = IdentityOwners.Find(Identity))
				{
					Result.AddError(
						TEXT("NKMLOC-INDEX-DUPLICATE"),
						FString::Printf(TEXT("Text identity is owned by both '%s' and '%s'."), **ExistingOwner, *IndexedDocument.SourcePath),
						Table.Id,
						Entry.Key);
					continue;
				}
				IdentityOwners.Add(Identity, IndexedDocument.SourcePath);

				FNKMLocalizationIndexedText& IndexedEntry = OutIndex.Entries.AddDefaulted_GetRef();
				IndexedEntry.Namespace = Table.Id;
				IndexedEntry.Key = Entry.Key;
				IndexedEntry.SourceString = Entry.SourceString;
				IndexedEntry.AssetPath = Table.AssetPath;
				IndexedEntry.SourcePath = IndexedDocument.SourcePath;
				IndexedEntry.MetaData = Entry.MetaData;
				for (const FString& Culture : Settings->SupportedCultures)
				{
					FindOrAddTranslation(IndexedEntry, Culture, OutIndex.NativeCulture);
				}
			}
		}
	}

	OutIndex.Entries.Sort([](const FNKMLocalizationIndexedText& A, const FNKMLocalizationIndexedText& B)
	{
		return A.Namespace == B.Namespace ? A.Key < B.Key : A.Namespace < B.Namespace;
	});
	RebuildSummaries(OutIndex);
	return !Result.HasErrors();
}

bool FNKMLocalizationTextIndexBuilder::ApplyPortableObjectString(
	const FString& Culture,
	const FString& PortableObjectText,
	FNKMLocalizationTextIndex& Index,
	FNKMLocalizationResult& Result, const bool bAllowUnknownIdentities)
{
	FPortableObjectFormatDOM PortableObject;
	FText ParseError;
	if (!PortableObject.FromString(PortableObjectText, &ParseError))
	{
		Result.AddError(TEXT("NKMLOC-INDEX-PO"), FString::Printf(TEXT("Culture '%s' PO is invalid: %s"), *Culture, *ParseError.ToString()));
		return false;
	}

	TMap<FString, int32, FDefaultSetAllocator, FLocKeyMapFuncs<int32>> IdentityToIndex;
	for (int32 EntryIndex = 0; EntryIndex < Index.Entries.Num(); ++EntryIndex)
	{
		IdentityToIndex.Add(MakeIdentity(Index.Entries[EntryIndex].Namespace, Index.Entries[EntryIndex].Key), EntryIndex);
		FNKMLocalizationIndexedTranslation& Translation = FindOrAddTranslation(Index.Entries[EntryIndex], Culture, Index.NativeCulture);
		if (Culture != Index.NativeCulture)
		{
			Translation = {Culture, FString(), ENKMLocalizationTranslationState::Missing};
		}
	}

	for (auto Iterator = PortableObject.GetEntriesIterator(); Iterator; ++Iterator)
	{
		const TSharedPtr<FPortableObjectEntry>& POEntry = Iterator.Value();
		if (!POEntry.IsValid() || POEntry->MsgId.IsEmpty())
		{
			continue;
		}

		FString Namespace;
		FString Key;
		FString Source;
		FString TranslationText;
		PortableObjectPipeline::ParseBasicPOFileEntry(
			*POEntry,
			Namespace,
			Key,
			Source,
			TranslationText,
			ELocalizedTextCollapseMode::IdenticalTextIdAndSource,
			EPortableObjectFormat::Unreal);
		if (Key.IsEmpty())
		{
			continue;
		}

		const FString Identity = MakeIdentity(Namespace, Key);
		int32* FoundIndex = IdentityToIndex.Find(Identity);
		if (!FoundIndex)
		{
			if (!bAllowUnknownIdentities) { continue; }
			FNKMLocalizationIndexedText& Added = Index.Entries.AddDefaulted_GetRef();
			Added.Namespace = Namespace;
			Added.Key = Key;
			Added.SourceString = Source;
			Added.Origin = ENKMLocalizationTextOrigin::UnrealGathered;
			for (const FString& ConfiguredCulture : GetDefault<UNKMLocalizationSettings>()->SupportedCultures)
			{
				FindOrAddTranslation(Added, ConfiguredCulture, Index.NativeCulture);
			}
			const int32 AddedIndex = Index.Entries.Num() - 1;
			IdentityToIndex.Add(Identity, AddedIndex);
			FoundIndex = IdentityToIndex.Find(Identity);
		}

		FNKMLocalizationIndexedText& IndexedEntry = Index.Entries[*FoundIndex];
		FNKMLocalizationIndexedTranslation& IndexedTranslation = FindOrAddTranslation(IndexedEntry, Culture, Index.NativeCulture);
		if (Culture == Index.NativeCulture)
		{
			IndexedTranslation.Translation = IndexedEntry.SourceString;
			IndexedTranslation.State = ENKMLocalizationTranslationState::Native;
			continue;
		}

		IndexedTranslation.Translation = TranslationText;
		const bool bFuzzy = POEntry->Flags.ContainsByPredicate(
			[](const FString& Flag) { return Flag.Contains(TEXT("fuzzy"), ESearchCase::IgnoreCase); });
		if (bFuzzy || !Source.Equals(IndexedEntry.SourceString, ESearchCase::CaseSensitive))
		{
			IndexedTranslation.State = ENKMLocalizationTranslationState::Stale;
		}
		else if (TranslationText.IsEmpty())
		{
			IndexedTranslation.State = ENKMLocalizationTranslationState::Missing;
		}
		else if (!IsValidIndexedTranslation(IndexedEntry, TranslationText, Culture))
		{
			IndexedTranslation.State = ENKMLocalizationTranslationState::Invalid;
		}
		else
		{
			IndexedTranslation.State = ENKMLocalizationTranslationState::Translated;
		}
	}

	RebuildSummaries(Index);
	return true;
}

bool FNKMLocalizationTextIndexBuilder::ValidateTranslations(const FNKMLocalizationTextIndex& Index, FNKMLocalizationResult& Result)
{
	for (const FNKMLocalizationIndexedText& Entry : Index.Entries)
	{
		FNKMTextArgumentTypes Types;
		FNKMTextFormatValidator::InferArgumentTypes(Entry.SourceString, Types);
		TArray<FString> TypeErrors;
		FNKMTextFormatValidator::ReadArgumentTypes(Entry.MetaData, Types, TypeErrors);
		for (const FString& Error : TypeErrors) { Result.AddError(TEXT("NKMLOC-FORMAT-TYPE"), Error, Entry.Namespace, Entry.Key); }
		for (const FNKMLocalizationIndexedTranslation& Translation : Entry.Translations)
		{
			if (Translation.State == ENKMLocalizationTranslationState::Invalid)
			{
				Result.AddError(TEXT("NKMLOC-TRANSLATION-FORMAT"),
					TEXT("Invalid translated format or case-sensitive argument mismatch in culture '") + Translation.Culture + TEXT("'."), Entry.Namespace, Entry.Key);
			}
			else if (Translation.State == ENKMLocalizationTranslationState::Translated || Translation.State == ENKMLocalizationTranslationState::Native)
			{
				TArray<FString> Errors, Warnings;
				FNKMTextFormatValidator::Validate(Translation.Translation, Translation.Culture, Types, Errors, Warnings);
				for (const FString& Error : Errors) { Result.AddError(TEXT("NKMLOC-TRANSLATION-FORMAT"), Translation.Culture + TEXT(": ") + Error, Entry.Namespace, Entry.Key); }
				for (const FString& Warning : Warnings) { Result.AddWarning(TEXT("NKMLOC-TRANSLATION-FORMAT-CULTURE"), Translation.Culture + TEXT(": ") + Warning, Entry.Namespace, Entry.Key); }
			}
		}
	}
	return !Result.HasErrors();
}

FNKMLocalizationDocument FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(
	const FNKMLocalizationTextIndex& Index)
{
	FNKMLocalizationDocument Merged;
	Merged.Target = Index.Target;
	Merged.NativeCulture = Index.NativeCulture;
	TMap<FString, int32> TableIndexes;
	for (const FNKMLocalizationIndexedText& Entry : Index.Entries)
	{
		if (Entry.Origin != ENKMLocalizationTextOrigin::NKMSource)
		{
			continue;
		}
		int32* ExistingIndex = TableIndexes.Find(Entry.Namespace);
		if (!ExistingIndex)
		{
			FNKMLocalizationTable& Table = Merged.Tables.AddDefaulted_GetRef();
			Table.Id = Entry.Namespace;
			Table.AssetPath = Entry.AssetPath;
			TableIndexes.Add(Entry.Namespace, Merged.Tables.Num() - 1);
			ExistingIndex = TableIndexes.Find(Entry.Namespace);
		}
		Merged.Tables[*ExistingIndex].Entries.Add({Entry.Key, Entry.SourceString, Entry.MetaData});
	}
	for (auto& Table : Merged.Tables)
	{
		for (const auto& Source : Index.Documents)
		{
			if (!Source.Document.Tables.ContainsByPredicate([&](const auto& T) { return T.AssetPath == Table.AssetPath; })) { continue; }
			FString Path = FPaths::ConvertRelativePathToFull(Source.SourcePath);
			FPaths::MakePathRelativeTo(Path, *FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()));
			Table.OwnerSourceFiles.AddUnique(Path);
		}
		Table.OwnerSourceFiles.Sort();
	}
	return Merged;
}

bool FNKMLocalizationTextIndexBuilder::WriteJson(
	const FString& OutputPath,
	const FNKMLocalizationTextIndex& Index,
	FNKMLocalizationResult& Result)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), 1);
	Root->SetStringField(TEXT("target"), Index.Target);
	Root->SetStringField(TEXT("nativeCulture"), Index.NativeCulture);
	Root->SetNumberField(TEXT("sourceFileCount"), Index.Documents.Num());

	TArray<TSharedPtr<FJsonValue>> Entries;
	for (const FNKMLocalizationIndexedText& Entry : Index.Entries)
	{
		TSharedRef<FJsonObject> EntryJson = MakeShared<FJsonObject>();
		EntryJson->SetStringField(TEXT("namespace"), Entry.Namespace);
		EntryJson->SetStringField(TEXT("key"), Entry.Key);
		EntryJson->SetStringField(TEXT("source"), Entry.SourceString);
		EntryJson->SetStringField(TEXT("origin"), Entry.Origin == ENKMLocalizationTextOrigin::NKMSource ? TEXT("nkmSource")
			: Entry.Origin == ENKMLocalizationTextOrigin::ManualStringTable ? TEXT("manualStringTable")
			: Entry.Origin == ENKMLocalizationTextOrigin::DataTable ? TEXT("dataTable") : TEXT("unrealGathered"));
		EntryJson->SetStringField(TEXT("assetPath"), Entry.AssetPath);
		EntryJson->SetStringField(TEXT("sourcePath"), Entry.SourcePath);
		TSharedRef<FJsonObject> MetaDataJson = MakeShared<FJsonObject>();
		for (const TPair<FName, FString>& Pair : Entry.MetaData)
		{
			MetaDataJson->SetStringField(Pair.Key.ToString(), Pair.Value);
		}
		EntryJson->SetObjectField(TEXT("metadata"), MetaDataJson);
		TArray<TSharedPtr<FJsonValue>> Translations;
		for (const FNKMLocalizationIndexedTranslation& Translation : Entry.Translations)
		{
			TSharedRef<FJsonObject> TranslationJson = MakeShared<FJsonObject>();
			TranslationJson->SetStringField(TEXT("culture"), Translation.Culture);
			TranslationJson->SetStringField(TEXT("state"), LexToString(Translation.State));
			TranslationJson->SetStringField(TEXT("translation"), Translation.Translation);
			Translations.Add(MakeShared<FJsonValueObject>(TranslationJson));
		}
		EntryJson->SetArrayField(TEXT("translations"), Translations);
		Entries.Add(MakeShared<FJsonValueObject>(EntryJson));
	}
	Root->SetArrayField(TEXT("entries"), Entries);

	TArray<TSharedPtr<FJsonValue>> Summaries;
	for (const FNKMLocalizationCultureSummary& Summary : Index.CultureSummaries)
	{
		TSharedRef<FJsonObject> SummaryJson = MakeShared<FJsonObject>();
		SummaryJson->SetStringField(TEXT("culture"), Summary.Culture);
		SummaryJson->SetNumberField(TEXT("total"), Summary.Total);
		SummaryJson->SetNumberField(TEXT("native"), Summary.Native);
		SummaryJson->SetNumberField(TEXT("notGenerated"), Summary.NotGenerated);
		SummaryJson->SetNumberField(TEXT("missing"), Summary.Missing);
		SummaryJson->SetNumberField(TEXT("translated"), Summary.Translated);
		SummaryJson->SetNumberField(TEXT("stale"), Summary.Stale);
		SummaryJson->SetNumberField(TEXT("invalid"), Summary.Invalid);
		Summaries.Add(MakeShared<FJsonValueObject>(SummaryJson));
	}
	Root->SetArrayField(TEXT("cultures"), Summaries);

	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	if (!FJsonSerializer::Serialize(Root, Writer) || !SaveTextIndexJsonAtomically(OutputPath, Json))
	{
		Result.AddError(TEXT("NKMLOC-INDEX-WRITE"), FString::Printf(TEXT("Failed to write text index '%s'."), *OutputPath));
		return false;
	}
	return true;
}

FString FNKMLocalizationTextIndexBuilder::GetDefaultOutputPath()
{
	return FPaths::ProjectSavedDir() / TEXT("NKMLocalization") /
		(GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName + TEXT("Index.json"));
}

FString FNKMLocalizationTextIndexBuilder::LexToString(const ENKMLocalizationTranslationState State)
{
	switch (State)
	{
	case ENKMLocalizationTranslationState::Native: return TEXT("native");
	case ENKMLocalizationTranslationState::NotGenerated: return TEXT("notGenerated");
	case ENKMLocalizationTranslationState::Missing: return TEXT("missing");
	case ENKMLocalizationTranslationState::Translated: return TEXT("translated");
	case ENKMLocalizationTranslationState::Stale: return TEXT("stale");
	case ENKMLocalizationTranslationState::Invalid: return TEXT("invalid");
	default: return TEXT("unknown");
	}
}
