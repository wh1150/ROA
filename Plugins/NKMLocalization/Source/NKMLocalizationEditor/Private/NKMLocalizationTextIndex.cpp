#include "NKMLocalizationTextIndex.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Internationalization/Text.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationSourceReader.h"
#include "NKMLocalizationValidator.h"
#include "PortableObjectFormatDOM.h"
#include "PortableObjectPipeline.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FString MakeIdentity(const FString& Namespace, const FString& Key)
	{
		return (Namespace + TEXT("::") + Key).ToLower();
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
		SourceArguments.Sort();
		TranslationArguments.Sort();
		return SourceArguments == TranslationArguments;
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

bool FNKMLocalizationTextIndexBuilder::Build(
	FNKMLocalizationTextIndex& OutIndex,
	FNKMLocalizationResult& Result)
{
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	const FString SourceRoot = FPaths::ConvertRelativePathToFull(
		FPaths::ProjectDir() / Settings->GetNormalizedAuthoringSourceRoot());
	TArray<FString> SourceFiles;
	DiscoverSourceFiles(SourceRoot, SourceFiles);

	TArray<FNKMLocalizationIndexedDocument> Documents;
	for (const FString& SourceFile : SourceFiles)
	{
		FNKMLocalizationSourceContext Context;
		Context.Target = Settings->LocalizationTargetName;
		Context.NativeCulture = Settings->NativeCulture;
		FString RelativePath = SourceFile;
		FPaths::MakePathRelativeTo(RelativePath, *SourceRoot);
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
		if (!FNKMLocalizationSourceReader::LoadFile(SourceFile, Context, IndexedDocument.Document, Result)
			|| !FNKMLocalizationValidator::Validate(IndexedDocument.Document, Result))
		{
			Result.AddError(
				TEXT("NKMLOC-INDEX-SOURCE"),
				FString::Printf(TEXT("Authoring source could not be indexed: %s"), *SourceFile));
		}
	}

	if (SourceFiles.IsEmpty())
	{
		Result.AddError(TEXT("NKMLOC-INDEX-EMPTY"), FString::Printf(TEXT("No JSON or CSV authoring sources were found beneath '%s'."), *SourceRoot));
	}
	if (Result.HasErrors() || !BuildFromDocuments(Documents, OutIndex, Result))
	{
		return false;
	}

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
		if (!ApplyPortableObjectString(Culture, POText, OutIndex, Result))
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
	TMap<FString, FString> IdentityOwners;
	TMap<FString, FString> TableAssets;
	TMap<FString, FString> CanonicalTableIds;

	for (const FNKMLocalizationIndexedDocument& IndexedDocument : Documents)
	{
		for (const FNKMLocalizationTable& Table : IndexedDocument.Document.Tables)
		{
			const FString FoldedTable = Table.Id.ToLower();
			if (const FString* CanonicalTableId = CanonicalTableIds.Find(FoldedTable))
			{
				if (*CanonicalTableId != Table.Id)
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
				const FString Identity = MakeIdentity(Table.Id, Entry.Key);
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
	FNKMLocalizationResult& Result)
{
	FPortableObjectFormatDOM PortableObject;
	FText ParseError;
	if (!PortableObject.FromString(PortableObjectText, &ParseError))
	{
		Result.AddError(TEXT("NKMLOC-INDEX-PO"), FString::Printf(TEXT("Culture '%s' PO is invalid: %s"), *Culture, *ParseError.ToString()));
		return false;
	}

	TMap<FString, int32> IdentityToIndex;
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
		if (Namespace.IsEmpty() || Key.IsEmpty())
		{
			continue;
		}

		const FString Identity = MakeIdentity(Namespace, Key);
		int32* FoundIndex = IdentityToIndex.Find(Identity);
		if (!FoundIndex)
		{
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
		if (bFuzzy || Source != IndexedEntry.SourceString)
		{
			IndexedTranslation.State = ENKMLocalizationTranslationState::Stale;
		}
		else if (TranslationText.IsEmpty())
		{
			IndexedTranslation.State = ENKMLocalizationTranslationState::Missing;
		}
		else if (!HasSameIndexedFormatArguments(IndexedEntry.SourceString, TranslationText))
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
		EntryJson->SetStringField(TEXT("origin"), Entry.Origin == ENKMLocalizationTextOrigin::NKMSource ? TEXT("nkmSource") : TEXT("unrealGathered"));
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
