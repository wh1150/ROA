#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "NKMTextRef.h"
#include "NKMDialogueTypes.generated.h"

UENUM(BlueprintType)
enum class ENKMDialogueNodeType : uint8
{
	Entry,
	Line,
	Choice,
	Branch,
	Jump,
	End
};

UENUM(BlueprintType)
enum class ENKMDialogueConditionSource : uint8
{
	TargetPlayerASC
};

UENUM(BlueprintType)
enum class ENKMDialogueMetadataValueType : uint8
{
	Name,
	GameplayTag
};

USTRUCT(BlueprintType)
struct TERGAME_API FNKMDialoguePresentation
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	FGameplayTag StyleTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	FGameplayTag EnterCueTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	FGameplayTag ExitCueTag;
};

USTRUCT(BlueprintType)
struct TERGAME_API FNKMDialogueMetadataValue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName FieldId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	ENKMDialogueMetadataValueType Type = ENKMDialogueMetadataValueType::Name;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName NameValue;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FGameplayTag GameplayTagValue;
};

USTRUCT(BlueprintType)
struct TERGAME_API FNKMDialogueCondition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	ENKMDialogueConditionSource Source = ENKMDialogueConditionSource::TargetPlayerASC;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FGameplayTag TypeTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FGameplayTag ValueTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FGameplayTagContainer AllTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FGameplayTagContainer AnyTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FGameplayTagContainer NoneTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	bool bNegate = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FNKMDialogueBranchCase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName CaseId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FNKMDialogueCondition Condition;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName TargetNodeId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FNKMDialogueChoice
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Choice")
	FName ChoiceId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Choice")
	FName TextId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Choice")
	FNKMTextRef LabelText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Choice")
	FName TargetNodeId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FNKMDialogueNodeData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName NodeId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	ENKMDialogueNodeType Type = ENKMDialogueNodeType::Line;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName NextNodeId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName SpeakerId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName TextId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FNKMTextRef ContentText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	FGameplayTag EmotionTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	FGameplayTag PresentationCueTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	TArray<FNKMDialogueMetadataValue> PresentationData;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Branch")
	TArray<FNKMDialogueBranchCase> BranchCases;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Choice")
	TArray<FNKMDialogueChoice> Choices;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Branch")
	FName DefaultNodeId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Jump")
	FName JumpTargetNodeId;
};
