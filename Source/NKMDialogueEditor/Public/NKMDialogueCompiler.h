#pragma once

#include "CoreMinimal.h"

class UNKMDialogueScriptDataAsset;

struct NKMDIALOGUEEDITOR_API FNKMDialogueRule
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

struct NKMDIALOGUEEDITOR_API FNKMDialogueRuleSet
{
	int32 Version = 0;
	TArray<FNKMDialogueRule> Rules;
};

struct NKMDIALOGUEEDITOR_API FNKMDialogueProjectSchema
{
	int32 SchemaVersion = 0;
	FString SchemaHash;
	TSet<FString> NodeTypes;
	TMap<FName, FString> GameplayTagRoots;
	TMap<FName, TSet<FName>> EnumValues;
};

enum class ENKMDialogueCompileResult : uint8
{
	Succeeded,
	UpToDate,
	Failed
};

struct NKMDIALOGUEEDITOR_API FNKMDialogueLocalizationSourceRecord
{
	FName Domain;
	FName TextId;
	FString Source;
	FName DialogueId;
	FName NodeId;
	FName SpeakerId;
	FName ChoiceId;
};

struct NKMDIALOGUEEDITOR_API FNKMDialogueCompileOutput
{
	ENKMDialogueCompileResult Result = ENKMDialogueCompileResult::Failed;
	FString SourcePath;
	FString GeneratedAssetPath;
	FString SourceHash;
	FString SchemaHash;
	FName RuleId;
	FName DialogueId;
	FString Error;
	TArray<FNKMDialogueLocalizationSourceRecord> LocalizationRecords;
};

/** Editor-only JSON-to-runtime-asset compiler. It never mutates an existing asset before validation succeeds. */
class NKMDIALOGUEEDITOR_API FNKMDialogueCompiler
{
public:
	static constexpr int32 CompilerVersion = 4;

	static bool LoadRuleSet(const FString& RuleSetPath, FNKMDialogueRuleSet& OutRuleSet, FString& OutError);
	static bool LoadProjectSchema(
		const FNKMDialogueRule& Rule,
		FNKMDialogueProjectSchema& OutSchema,
		FString& OutError);
	static bool DiscoverSources(const FNKMDialogueRule& Rule, TArray<FString>& OutSourcePaths, FString& OutError);
	static bool BuildOutputAssetPath(
		const FNKMDialogueRule& Rule,
		const FString& SourcePath,
		FString& OutAssetPath,
		FString& OutError);
	static FString ComputeSourceHash(const FString& SourceText);
	/** Builds the smallest valid current-schema source: an Entry node connected to an End node. */
	static bool BuildStarterSource(const FString& DialogueId, FString& OutSourceText, FString& OutError);

	/** Parses source data without touching a package. Speaker assets are resolved during CompileFile. */
	static bool ParseSource(
		const FString& SourceText,
		const FNKMDialogueRule& Rule,
		UNKMDialogueScriptDataAsset& OutAsset,
		TArray<FName>& OutSpeakerIds,
		TArray<FNKMDialogueLocalizationSourceRecord>& OutLocalizationRecords,
		FString& OutError);

	static FNKMDialogueCompileOutput CompileFile(const FNKMDialogueRule& Rule, const FString& SourcePath);
	/** Compiles one registered source after checking project-wide generated-path collisions. */
	static bool CompileSource(
		const FNKMDialogueRuleSet& RuleSet,
		int32 RuleIndex,
		const FString& SourcePath,
		FNKMDialogueCompileOutput& OutResult,
		FString& OutError);
	static bool CompileRuleSet(
		const FNKMDialogueRuleSet& RuleSet,
		TArray<FNKMDialogueCompileOutput>& OutResults,
		FString& OutError);
	/** Reports generated Dialogue assets whose recorded source no longer exists in the RuleSet. */
	static bool FindStaleGeneratedAssets(
		const FNKMDialogueRuleSet& RuleSet,
		TArray<FString>& OutObjectPaths,
		FString& OutError);
};
