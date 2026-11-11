#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "NKMTextRef.h"
#include "StructUtils/InstancedStruct.h"
#include "Dialogue/TerDialogueActionResult.h"
#include "TerDialogueTypes.generated.h"

UENUM(BlueprintType)
enum class ETerDialogueNodeType : uint8
{
	Entry,
	Line,
	Choice,
	Branch,
	Jump,
	Action,
	SubDialogue,
	Return,
	End,
	Delay,
	SetUIVisibility,
	Fork,
	Parallel,
	Join,
	Merge
};

UENUM(BlueprintType)
enum class ETerDialogueExecutionMode : uint8
{
	Dialogue,
	CinematicOnly
};

UENUM(BlueprintType)
enum class ETerDialogueConditionSource : uint8
{
	TargetPlayerASC,
	DialogueContextTags,
	ActionResult
};

UENUM(BlueprintType)
enum class ETerDialogueAdvancePolicy : uint8
{
	Manual,
	Timed
};

UENUM(BlueprintType)
enum class ETerDialogueActionWaitPolicy : uint8
{
	FireAndForget,
	WaitForCompletion
};

UENUM(BlueprintType)
enum class ETerDialogueMetadataValueType : uint8
{
	Name,
	GameplayTag
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialoguePresentation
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
struct TERGAME_API FTerDialogueMetadataValue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName FieldId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	ETerDialogueMetadataValueType Type = ETerDialogueMetadataValueType::Name;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName NameValue;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FGameplayTag GameplayTagValue;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueCondition
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Result", meta=(EditCondition="Source == ETerDialogueConditionSource::ActionResult", EditConditionHides))
	FTerDialogueResultPredicate Result;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	ETerDialogueConditionSource Source = ETerDialogueConditionSource::TargetPlayerASC;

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
struct TERGAME_API FTerDialogueBranchCase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName CaseId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FTerDialogueCondition Condition;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName TargetNodeId;
};

/** Describes how one named FText format argument is resolved at runtime. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueFormatBinding
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue|Format")
	FString ArgumentName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue|Format")
	ENKMTextFormatArgumentType ArgumentType = ENKMTextFormatArgumentType::Text;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue|Format")
	FName ProviderId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue|Format")
	FName ValueKey;
};

/** One stable value key explicitly exposed by a Dialogue context provider. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueProvidedValueDescriptor
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dialogue|Provider")
	FName ValueKey;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dialogue|Provider")
	ENKMTextFormatArgumentType ValueType = ENKMTextFormatArgumentType::Text;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dialogue|Provider")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Dialogue|Provider", meta=(MultiLine=true))
	FText Description;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueChoice
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Choice")
	FName ChoiceId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Choice")
	FName TextId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Choice")
	FNKMTextRef LabelText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Choice")
	TArray<FTerDialogueFormatBinding> FormatBindings;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Choice")
	FName TargetNodeId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialogueNodeData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName NodeId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	ETerDialogueNodeType Type = ETerDialogueNodeType::Line;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName NextNodeId;

	/** Game-time delay; zero continues immediately without scheduling a timer. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Delay", meta=(ClampMin="0.0"))
	float DelaySeconds = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	bool bUIVisible = true;

	/** Structured concurrent lanes. Each lane must reach the configured Join/Merge. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Parallel")
	TArray<FName> ParallelTargets;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Parallel")
	FName JoinNodeId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName SpeakerId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FName TextId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue")
	FNKMTextRef ContentText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Format")
	TArray<FTerDialogueFormatBinding> FormatBindings;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	FGameplayTag EmotionTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	FGameplayTag PresentationCueTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	TArray<FTerDialogueMetadataValue> PresentationData;

	/** Optional localized voice asset. The soft path keeps authoring independent from cook-time residency. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Voice")
	FSoftObjectPath VoiceAsset;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Voice", meta=(ClampMin="0.0"))
	float MinimumDisplaySeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	ETerDialogueAdvancePolicy AdvancePolicy = ETerDialogueAdvancePolicy::Manual;

	/** CinematicOnly Timed Lines may continue the graph while this line remains active. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Presentation")
	bool bContinueImmediately = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Branch")
	TArray<FTerDialogueBranchCase> BranchCases;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Choice")
	TArray<FTerDialogueChoice> Choices;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Branch")
	FName DefaultNodeId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Jump")
	FName JumpTargetNodeId;

	/** Registered gameplay action identifier and schema-light payload. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Action")
	FName ActionId;

	/** When set, dispatch through GameplayMessageRouter instead of the legacy handler. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Action", meta=(Categories="Ter.Dialogue"))
	FGameplayTag ActionTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Action")
	ETerDialogueActionWaitPolicy ActionWaitPolicy = ETerDialogueActionWaitPolicy::FireAndForget;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Action", meta=(ClampMin="0.01"))
	float ActionTimeoutSeconds = 30.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Result") FName ResultKey;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Result") FName ExecutionFailureTarget;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Skip") bool bAllowActionSkip = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Skip") bool bSkipFireAndForget = false;
	/** Child result key -> caller result key. Explicit exports only. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Result") TMap<FName, FName> SubDialogueResultExports;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Action")
	TArray<FTerDialogueMetadataValue> ActionData;
	/** Optional typed payload. Legacy ActionData is retained separately and is not guessed/migrated. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Action")
	FInstancedStruct ActionPayload;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|Action")
	int32 ActionPayloadVersion = 0;

	/** Compiled Dialogue asset to call; Return/End resumes at this node's Next target. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dialogue|SubDialogue")
	FSoftObjectPath SubDialogueAsset;
};
