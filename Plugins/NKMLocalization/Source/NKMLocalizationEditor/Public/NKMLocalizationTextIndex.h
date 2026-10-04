#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationTypes.h"

enum class ENKMLocalizationTextOrigin : uint8
{
	NKMSource,
	UnrealGathered,
	ManualStringTable,
	DataTable
};

enum class ENKMLocalizationTranslationState : uint8
{
	Native,
	NotGenerated,
	Missing,
	Translated,
	Stale,
	Invalid
};

struct FNKMLocalizationIndexedDocument
{
	FString SourcePath;
	FNKMLocalizationDocument Document;
};

struct FNKMLocalizationIndexedTranslation
{
	FString Culture;
	FString Translation;
	ENKMLocalizationTranslationState State = ENKMLocalizationTranslationState::NotGenerated;
};

struct FNKMLocalizationIndexedText
{
	FString Namespace;
	FString Key;
	FString SourceString;
	FString AssetPath;
	FString SourcePath;
	ENKMLocalizationTextOrigin Origin = ENKMLocalizationTextOrigin::NKMSource;
	TMap<FName, FString> MetaData;
	TArray<FNKMLocalizationIndexedTranslation> Translations;
};

struct FNKMLocalizationCultureSummary
{
	FString Culture;
	int32 Total = 0;
	int32 Native = 0;
	int32 NotGenerated = 0;
	int32 Missing = 0;
	int32 Translated = 0;
	int32 Stale = 0;
	int32 Invalid = 0;
};

struct FNKMLocalizationTextIndex
{
	FString Target;
	FString NativeCulture;
	TArray<FNKMLocalizationIndexedDocument> Documents;
	TArray<FNKMLocalizationIndexedText> Entries;
	TArray<FNKMLocalizationCultureSummary> CultureSummaries;
};

class NKMLOCALIZATIONEDITOR_API FNKMLocalizationTextIndexBuilder
{
public:
	/** Returns every supported JSON/CSV authoring source beneath RootPath in deterministic order. */
	static void DiscoverSourceFiles(const FString& RootPath, TArray<FString>& OutSourceFiles);

	/** Builds the project index from all supported authoring files and existing Unreal PO files. */
	static bool Build(FNKMLocalizationTextIndex& OutIndex, FNKMLocalizationResult& Result);
	/** Shared source discovery/context resolution for every publication entry point. */
	static bool LoadSourceDocuments(TArray<FNKMLocalizationIndexedDocument>& Documents, FNKMLocalizationResult& Result,
		const FString& ReplacementPath = FString(), const FNKMLocalizationDocument* Replacement = nullptr);
	static bool MergeRegisteredSource(const FString& SourcePath, const FNKMLocalizationDocument& Document,
		FNKMLocalizationDocument& Merged, FNKMLocalizationResult& Result);

	/** Pure document merge/index step exposed for deterministic automation tests. */
	static bool BuildFromDocuments(
		const TArray<FNKMLocalizationIndexedDocument>& Documents,
		FNKMLocalizationTextIndex& OutIndex,
		FNKMLocalizationResult& Result);
	/** Adds live table entries without treating them as JSON synchronization inputs. */
	static bool AddStringTable(const FNKMLocalizationTable& Table, FNKMLocalizationTextIndex& Index, FNKMLocalizationResult& Result);
	/** Uses Unreal's property gatherer so direct FText identities match native Gather. Never modifies the table. */
	static bool AddDataTable(const class UDataTable* Table, FNKMLocalizationTextIndex& Index, FNKMLocalizationResult& Result);

	/** Applies one culture PO and adds Unreal-gathered identities not owned by NKM source files. */
	static bool ApplyPortableObjectString(
		const FString& Culture,
		const FString& PortableObjectText,
		FNKMLocalizationTextIndex& Index,
		FNKMLocalizationResult& Result,
		bool bAllowUnknownIdentities = true);

	/** Combines source documents by String Table so a sync never removes keys owned by another file. */
	static FNKMLocalizationDocument MakeMergedSourceDocument(const FNKMLocalizationTextIndex& Index);

	static bool WriteJson(
		const FString& OutputPath,
		const FNKMLocalizationTextIndex& Index,
		FNKMLocalizationResult& Result);

	static FString GetDefaultOutputPath();
	/** Missing translations are allowed; invalid translated format patterns are not publishable. */
	static bool ValidateTranslations(const FNKMLocalizationTextIndex& Index, FNKMLocalizationResult& Result);
	static FString LexToString(ENKMLocalizationTranslationState State);
};
