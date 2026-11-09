#pragma once

#include "CoreMinimal.h"
#include "NKMTextRef.h"

class UTerDialogueScriptDataAsset;
class FNKMLocalizationPublishTransaction;

struct TERDIALOGUEEDITOR_API FTerDialogueRule
{
	FName Id;
	FString SourceRoot;
	FString IncludePattern;
	FString SchemaPath;
	FString OutputAssetRoot;
	FString AssetNamePrefix;
	FString StripSourcePrefix;
	bool bPreserveSourceSubdirectories = true;
	FString SpeakerAssetRoot;
	FString SpeakerAssetNamePrefix;
	bool bCreateMissingSpeakerAssets = false;
	FName LocalizationDomain;
	FString LocalizationSourcePath;
};

struct TERDIALOGUEEDITOR_API FTerDialogueRuleSet
{
	int32 Version = 0;
	TArray<FTerDialogueRule> Rules;
};

struct TERDIALOGUEEDITOR_API FTerDialogueProjectSchema
{
	int32 SchemaVersion = 0;
	FString SchemaHash;
	TSet<FString> NodeTypes;
	TMap<FName, FString> GameplayTagRoots;
	TMap<FName, TSet<FName>> EnumValues;
};

enum class ETerDialogueCompileResult : uint8
{
	Succeeded,
	UpToDate,
	Failed
};

struct TERDIALOGUEEDITOR_API FTerDialogueLocalizationSourceRecord
{
	FName Domain;
	FName TextId;
	FString Source;
	FName DialogueId;
	FName NodeId;
	FName SpeakerId;
	FName ChoiceId;
	FNKMTextArgumentTypes ArgumentTypes;
	bool bSpeakerDisplayName = false;
};

struct TERDIALOGUEEDITOR_API FTerDialogueCompileOutput
{
	ETerDialogueCompileResult Result = ETerDialogueCompileResult::Failed;
	FString SourcePath;
	FString GeneratedAssetPath;
	FString SourceHash;
	FString SchemaHash;
	FName RuleId;
	FName DialogueId;
	FString Error;
	TArray<FTerDialogueLocalizationSourceRecord> LocalizationRecords;
};

/** Editor-only JSON-to-runtime-asset compiler. It never mutates an existing asset before validation succeeds. */
class TERDIALOGUEEDITOR_API FTerDialogueCompiler
{
public:
	static constexpr int32 CompilerVersion = 10;

	static bool LoadRuleSet(const FString& RuleSetPath, FTerDialogueRuleSet& OutRuleSet, FString& OutError);
	static bool LoadProjectSchema(
		const FTerDialogueRule& Rule,
		FTerDialogueProjectSchema& OutSchema,
		FString& OutError);
	static bool DiscoverSources(const FTerDialogueRule& Rule, TArray<FString>& OutSourcePaths, FString& OutError);
	static bool BuildOutputAssetPath(
		const FTerDialogueRule& Rule,
		const FString& SourcePath,
		FString& OutAssetPath,
		FString& OutError);
	static FString ComputeSourceHash(const FString& SourceText);
	/** Builds the smallest valid current-schema source: an Entry node connected to an End node. */
	static bool BuildStarterSource(const FString& DialogueId, FString& OutSourceText, FString& OutError);

	/** Parses source data without touching a package. Speaker assets are resolved during CompileFile. */
	static bool ParseSource(
		const FString& SourceText,
		const FTerDialogueRule& Rule,
		UTerDialogueScriptDataAsset& OutAsset,
		TArray<FName>& OutSpeakerIds,
		TArray<FTerDialogueLocalizationSourceRecord>& OutLocalizationRecords,
		FString& OutError);

	static FTerDialogueCompileOutput CompileFile(const FTerDialogueRule& Rule, const FString& SourcePath,
		FNKMLocalizationPublishTransaction* Transaction = nullptr);
	/** Compiles one registered source after checking project-wide generated-path collisions. */
	static bool CompileSource(
		const FTerDialogueRuleSet& RuleSet,
		int32 RuleIndex,
		const FString& SourcePath,
		FTerDialogueCompileOutput& OutResult,
		FString& OutError,
		FNKMLocalizationPublishTransaction* Transaction = nullptr);
	static bool CompileRuleSet(
		const FTerDialogueRuleSet& RuleSet,
		TArray<FTerDialogueCompileOutput>& OutResults,
		FString& OutError,
		FNKMLocalizationPublishTransaction* Transaction = nullptr);
	/** Reports generated Dialogue assets whose recorded source no longer exists in the RuleSet. */
	static bool FindStaleGeneratedAssets(
		const FTerDialogueRuleSet& RuleSet,
		TArray<FString>& OutObjectPaths,
		FString& OutError);
};
