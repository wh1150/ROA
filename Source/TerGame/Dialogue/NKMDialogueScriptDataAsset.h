#pragma once

#include "CoreMinimal.h"
#include "Dialogue/NKMDialogueTypes.h"
#include "Engine/DataAsset.h"
#include "NKMDialogueScriptDataAsset.generated.h"

class UNKMDialogueSpeakerDataAsset;

UCLASS(BlueprintType)
class TERGAME_API UNKMDialogueScriptDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	static constexpr int32 MinimumSupportedSchemaVersion = 4;
	static constexpr int32 SupportedSchemaVersion = 5;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue")
	int32 SchemaVersion = SupportedSchemaVersion;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName DialogueId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue|Localization")
	FName LocalizationTableId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	FNKMDialoguePresentation Presentation;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName EntryNodeId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue")
	TArray<FNKMDialogueNodeData> Nodes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dialogue")
	TArray<TObjectPtr<UNKMDialogueSpeakerDataAsset>> SpeakerAssets;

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

	bool ValidateDialogue(FText& OutError, bool bValidateLocalization = true, bool bRequireSpeakerAssets = true) const;
};
