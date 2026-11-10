#pragma once

#include "CoreMinimal.h"
#include "Dialogue/TerDialogueTypes.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphSchema.h"
#include "TerDialogueGraphEditorTypes.generated.h"

UENUM()
enum class ETerDialogueEditorConditionType : uint8
{
	GameplayTag,
	GameplayTagQuery
};

UENUM()
enum class ETerDialogueEditorTextFormat : uint8
{
	Plain,
	RichText
};

USTRUCT()
struct TERDIALOGUEEDITOR_API FTerDialogueEditorBranchCase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Branch")
	FName CaseId;
	UPROPERTY(EditAnywhere, Category="Branch")
	ETerDialogueConditionSource ConditionSource = ETerDialogueConditionSource::TargetPlayerASC;
	UPROPERTY(EditAnywhere, Category="Branch|Result", meta=(EditCondition="ConditionSource == ETerDialogueConditionSource::ActionResult", EditConditionHides))
	FTerDialogueResultPredicate Result;

	UPROPERTY(EditAnywhere, Category="Branch")
	ETerDialogueEditorConditionType ConditionType = ETerDialogueEditorConditionType::GameplayTag;

	UPROPERTY(EditAnywhere, Category="Branch", meta=(EditCondition="ConditionType == ETerDialogueEditorConditionType::GameplayTag", EditConditionHides))
	FGameplayTag ConditionTag;

	UPROPERTY(EditAnywhere, Category="Branch|Query", meta=(EditCondition="ConditionType == ETerDialogueEditorConditionType::GameplayTagQuery", EditConditionHides))
	FGameplayTagContainer AllTags;

	UPROPERTY(EditAnywhere, Category="Branch|Query", meta=(EditCondition="ConditionType == ETerDialogueEditorConditionType::GameplayTagQuery", EditConditionHides))
	FGameplayTagContainer AnyTags;

	UPROPERTY(EditAnywhere, Category="Branch|Query", meta=(EditCondition="ConditionType == ETerDialogueEditorConditionType::GameplayTagQuery", EditConditionHides))
	FGameplayTagContainer NoneTags;

	UPROPERTY(EditAnywhere, Category="Branch")
	bool bNegate = false;
};

USTRUCT()
struct TERDIALOGUEEDITOR_API FTerDialogueEditorChoice
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Choice")
	FName ChoiceId;

	UPROPERTY(EditAnywhere, Category="Choice")
	FName TextId;

	UPROPERTY(EditAnywhere, Category="Choice", meta=(MultiLine=true))
	FString SourceText;

	UPROPERTY(EditAnywhere, Category="Choice|Format", meta=(TitleProperty="ArgumentName"))
	TArray<FTerDialogueFormatBinding> FormatBindings;
};

/** Transient graph document. The JSON file remains the only authoring source of truth. */
UCLASS()
class TERDIALOGUEEDITOR_API UTerDialogueEdGraph : public UEdGraph
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Dialogue")
	FName DialogueId;

	/** CinematicOnly creates no dialogue UI. Timed Lines support optional subtitle messages/2D voice; manual Lines and Choices are rejected. */
	UPROPERTY(EditAnywhere, Category="Presentation")
	ETerDialogueExecutionMode ExecutionMode = ETerDialogueExecutionMode::Dialogue;

	UPROPERTY(EditAnywhere, Category="Presentation")
	FGameplayTag StyleTag;

	UPROPERTY(EditAnywhere, Category="Presentation")
	FGameplayTag EnterCueTag;

	UPROPERTY(EditAnywhere, Category="Presentation")
	FGameplayTag ExitCueTag;

	UPROPERTY(VisibleAnywhere, Category="Source")
	FString SourcePath;

	UPROPERTY(VisibleAnywhere, Category="Source")
	FName RuleId;

	int32 AllocateSourceOrder() { return NextSourceOrder++; }
	void SetNextSourceOrder(const int32 Value) { NextSourceOrder = Value; }

private:
	int32 NextSourceOrder = 0;
};

/** Editable representation of one current-schema node. Flow targets are owned by graph pin links. */
UCLASS()
class TERDIALOGUEEDITOR_API UTerDialogueEdGraphNode : public UEdGraphNode
{
	GENERATED_BODY()

public:
	static const FName FlowPinCategory;
	static const FName InputFlowPinSubCategory;
	static const FName NextFlowPinSubCategory;
	static const FName CaseFlowPinSubCategory;
	static const FName ChoiceFlowPinSubCategory;
	static const FName DefaultFlowPinSubCategory;
	static const FName JumpFlowPinSubCategory;
	static const FName InputPinName;
	static const FName NextPinName;
	static const FName DefaultPinName;
	static const FName TargetPinName;
	static FName MakeCasePinName(FName CaseId);
	static FName MakeChoicePinName(FName ChoiceId);
	static FName MakeParallelPinName(int32 Index) { return FName(*FString::Printf(TEXT("Lane.%d"), Index)); }
	static FName MakeChoiceTextId(FName NodeId, int32 Suffix);
	static bool TryMigrateLegacyChoiceTextId(FName NodeId, FName TextId, FName& OutMigratedTextId);
	/** Rewrites legacy generated Line/Choice text IDs in one Dialogue JSON string. Unchanged input is returned verbatim. */
	static bool MigrateLegacyChoiceTextIdsInJson(
		const FString& SourceJson,
		FString& OutMigratedJson,
		int32& OutMigratedTextIdCount,
		FString& OutError);

	UPROPERTY(VisibleAnywhere, Category="Node")
	ETerDialogueNodeType NodeType = ETerDialogueNodeType::Line;

	UPROPERTY(EditAnywhere, Category="Node")
	FName NodeId;

	UPROPERTY(EditAnywhere, Category="Delay", meta=(EditCondition="NodeType == ETerDialogueNodeType::Delay", EditConditionHides, ClampMin="0.0"))
	float DelaySeconds = 1.0f;

	UPROPERTY(EditAnywhere, Category="Presentation", meta=(EditCondition="NodeType == ETerDialogueNodeType::SetUIVisibility", EditConditionHides))
	bool bUIVisible = true;

	UPROPERTY(EditAnywhere, Category="Parallel", meta=(EditCondition="NodeType == ETerDialogueNodeType::Fork || NodeType == ETerDialogueNodeType::Parallel", EditConditionHides, ClampMin="2", ClampMax="16"))
	int32 ParallelLaneCount = 2;

	UPROPERTY(EditAnywhere, Category="Line", meta=(EditCondition="NodeType == ETerDialogueNodeType::Line", EditConditionHides))
	FName SpeakerId;

	UPROPERTY(EditAnywhere, Category="Line", meta=(EditCondition="NodeType == ETerDialogueNodeType::Line", EditConditionHides))
	FName TextId;

	UPROPERTY(EditAnywhere, Category="Line", meta=(MultiLine=true, EditCondition="NodeType == ETerDialogueNodeType::Line", EditConditionHides))
	FString SourceText;

	UPROPERTY(EditAnywhere, Category="Line|Format", meta=(EditCondition="NodeType == ETerDialogueNodeType::Line", EditConditionHides, TitleProperty="ArgumentName"))
	TArray<FTerDialogueFormatBinding> FormatBindings;

	UPROPERTY(EditAnywhere, Category="Line|Presentation", meta=(EditCondition="NodeType == ETerDialogueNodeType::Line", EditConditionHides, Categories="Ter.Dialogue.Emotion"))
	FGameplayTag EmotionTag;

	UPROPERTY(EditAnywhere, Category="Line|Presentation", meta=(EditCondition="NodeType == ETerDialogueNodeType::Line", EditConditionHides, Categories="Ter.Dialogue.Presentation"))
	FGameplayTag PresentationCueTag;

	UPROPERTY(EditAnywhere, Category="Line|Presentation", meta=(EditCondition="NodeType == ETerDialogueNodeType::Line", EditConditionHides, Categories="Ter.Dialogue.Motion.Enter"))
	FGameplayTag EnterMotionTag;

	UPROPERTY(EditAnywhere, Category="Line|Presentation", meta=(EditCondition="NodeType == ETerDialogueNodeType::Line", EditConditionHides))
	ETerDialogueEditorTextFormat TextFormat = ETerDialogueEditorTextFormat::Plain;

	UPROPERTY(EditAnywhere, Category="Line|Voice", meta=(EditCondition="NodeType == ETerDialogueNodeType::Line", EditConditionHides, AllowedClasses="/Script/Engine.SoundBase"))
	FSoftObjectPath VoiceAsset;

	UPROPERTY(EditAnywhere, Category="Line|Presentation", meta=(EditCondition="NodeType == ETerDialogueNodeType::Line", EditConditionHides, ClampMin="0.0"))
	float MinimumDisplaySeconds = 0.0f;
	UPROPERTY(EditAnywhere, Category="Line|Presentation", meta=(EditCondition="NodeType == ETerDialogueNodeType::Line", EditConditionHides))
	ETerDialogueAdvancePolicy AdvancePolicy = ETerDialogueAdvancePolicy::Manual;

	/** CinematicOnly Timed Line: keep subtitle/voice active while the graph executes its next node. The next Line replaces it. */
	UPROPERTY(EditAnywhere, Category="Line|Presentation", meta=(EditCondition="NodeType == ETerDialogueNodeType::Line && AdvancePolicy == ETerDialogueAdvancePolicy::Timed", EditConditionHides))
	bool bContinueImmediately = false;

	/** Ordered automatic routes. The first passing case wins. */
	UPROPERTY(EditAnywhere, Category="Branch", meta=(EditCondition="NodeType == ETerDialogueNodeType::Branch", EditConditionHides, TitleProperty="CaseId"))
	TArray<FTerDialogueEditorBranchCase> BranchCases;

	UPROPERTY(EditAnywhere, Category="Choice", meta=(EditCondition="NodeType == ETerDialogueNodeType::Choice", EditConditionHides, TitleProperty="ChoiceId"))
	TArray<FTerDialogueEditorChoice> Choices;

	UPROPERTY(EditAnywhere, Category="Action", meta=(EditCondition="NodeType == ETerDialogueNodeType::Action", EditConditionHides))
	FName ActionId;
	UPROPERTY(EditAnywhere, Category="Action", meta=(EditCondition="NodeType == ETerDialogueNodeType::Action", EditConditionHides, Categories="Ter.Dialogue"))
	FGameplayTag ActionTag;
	UPROPERTY(EditAnywhere, Category="Action", meta=(EditCondition="NodeType == ETerDialogueNodeType::Action", EditConditionHides))
	ETerDialogueActionWaitPolicy ActionWaitPolicy = ETerDialogueActionWaitPolicy::FireAndForget;
	UPROPERTY(EditAnywhere, Category="Action", meta=(EditCondition="NodeType == ETerDialogueNodeType::Action", EditConditionHides, ClampMin="0.01"))
	float ActionTimeoutSeconds = 30.0f;

	UPROPERTY(EditAnywhere, Category="Action", meta=(EditCondition="NodeType == ETerDialogueNodeType::Action", EditConditionHides))
	TMap<FName, FName> ActionParameters;
	/** Type is selected by the Action Tag schema; inner fields use native typed property editors. */
	UPROPERTY(EditAnywhere, Category="Action", meta=(StructTypeConst))
	FInstancedStruct ActionPayload;
	UPROPERTY(EditAnywhere, Category="Action|Result", meta=(EditCondition="NodeType == ETerDialogueNodeType::Action", EditConditionHides)) FName ResultKey;
	UPROPERTY(EditAnywhere, Category="Action|Result", meta=(EditCondition="NodeType == ETerDialogueNodeType::Action", EditConditionHides)) FName ExecutionFailureTarget;
	UPROPERTY(EditAnywhere, Category="Action|Skip", meta=(EditCondition="NodeType == ETerDialogueNodeType::Action", EditConditionHides)) bool bAllowActionSkip = true;
	UPROPERTY(EditAnywhere, Category="Action|Skip", meta=(EditCondition="NodeType == ETerDialogueNodeType::Action", EditConditionHides)) bool bSkipFireAndForget = false;
	UPROPERTY(EditAnywhere, Category="SubDialogue|Result", meta=(EditCondition="NodeType == ETerDialogueNodeType::SubDialogue", EditConditionHides)) TMap<FName, FName> SubDialogueResultExports;
	UFUNCTION() TArray<FString> GetActionResultKeys() const;
	UFUNCTION() TArray<FString> GetActionResultFields() const;
	UPROPERTY(VisibleAnywhere, Category="Action", meta=(EditCondition="NodeType == ETerDialogueNodeType::Action", EditConditionHides))
	int32 ActionPayloadVersion = 0;
	/** Explicitly replaces the typed payload with the current registry defaults; legacy fields are untouched. */
	UFUNCTION(CallInEditor, Category="Action")
	void UseRegisteredActionPayload();

	UPROPERTY(EditAnywhere, Category="SubDialogue", meta=(EditCondition="NodeType == ETerDialogueNodeType::SubDialogue", EditConditionHides, AllowedClasses="/Script/TerGame.TerDialogueScriptDataAsset"))
	FSoftObjectPath SubDialogueAsset;

	UPROPERTY()
	int32 SourceOrder = INDEX_NONE;

	virtual void AllocateDefaultPins() override;
	virtual void ReconstructNode() override;
	virtual void PostPlacedNewNode() override;
	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetTooltipText() const override;
	virtual FLinearColor GetNodeTitleColor() const override;
	FText GetNodeSourceText() const;
	virtual void AutowireNewNode(UEdGraphPin* FromPin) override;
	static void SetLocalizationStatus(UTerDialogueEdGraphNode* Node, const FString& Label, const FLinearColor& Color);
	static void ClearLocalizationStatus();

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	UEdGraphPin* GetInputPin() const;
	UEdGraphPin* GetOutputPin(FName PinName) const;
	void RegenerateIdentity();
	int32 GetLegacyChoiceTextIdMigrationCount() const { return LegacyChoiceTextIdMigrationCount; }

private:
	void NormalizeBranchCaseIds();
	int32 NormalizeChoiceIds();

	int32 LegacyChoiceTextIdMigrationCount = 0;
};

UCLASS()
class TERDIALOGUEEDITOR_API UTerDialogueEdGraphSchema : public UEdGraphSchema
{
	GENERATED_BODY()

public:
	virtual void GetGraphContextActions(FGraphContextMenuBuilder& ContextMenuBuilder) const override;
	virtual const FPinConnectionResponse CanCreateConnection(const UEdGraphPin* A, const UEdGraphPin* B) const override;
	virtual bool TryCreateConnection(UEdGraphPin* A, UEdGraphPin* B) const override;
	virtual bool ShouldHidePinDefaultValue(UEdGraphPin* Pin) const override { return true; }
	virtual FLinearColor GetPinTypeColor(const FEdGraphPinType& PinType) const override;
};
