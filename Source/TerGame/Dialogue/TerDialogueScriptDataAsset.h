#pragma once

#include "CoreMinimal.h"
#include "Dialogue/TerDialogueTypes.h"
#include "Engine/DataAsset.h"
#include "TerDialogueScriptDataAsset.generated.h"

class UTerDialogueSpeakerDataAsset;

UCLASS(BlueprintType)
class TERGAME_API UTerDialogueScriptDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	static constexpr int32 MinimumSupportedSchemaVersion = 4;
	static constexpr int32 SupportedSchemaVersion = 10;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue")
	int32 SchemaVersion = SupportedSchemaVersion;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName DialogueId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue|Localization")
	FName LocalizationTableId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	FTerDialoguePresentation Presentation;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	ETerDialogueExecutionMode ExecutionMode = ETerDialogueExecutionMode::Dialogue;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName EntryNodeId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue")
	TArray<FTerDialogueNodeData> Nodes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue")
	TArray<TObjectPtr<UTerDialogueSpeakerDataAsset>> SpeakerAssets;

#if WITH_EDITORONLY_DATA
	UPROPERTY(VisibleAnywhere, Category="Generated")
	FString GeneratedSourcePath;

	UPROPERTY(VisibleAnywhere, Category="Generated")
	FName GeneratedRuleId;

	UPROPERTY(VisibleAnywhere, Category="Generated")
	FString GeneratedSourceHash;

	UPROPERTY(VisibleAnywhere, Category="Generated")
	FString GeneratedSchemaHash;

	UPROPERTY(VisibleAnywhere, Category="Generated")
	FString GeneratedAssetPath;

	UPROPERTY(VisibleAnywhere, Category="Generated")
	int32 GeneratedCompilerVersion = 0;

	UPROPERTY(VisibleAnywhere, Category="Generated")
	FString LastCompileResult;
#endif

	bool ValidateDialogue(FText& OutError, bool bValidateLocalization = true, bool bRequireSpeakerAssets = true, bool bInitiallyVisible = true) const;
};
