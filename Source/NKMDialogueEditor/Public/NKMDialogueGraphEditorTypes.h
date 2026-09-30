#pragma once

#include "CoreMinimal.h"
#include "Dialogue/NKMDialogueTypes.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphSchema.h"
#include "NKMDialogueGraphEditorTypes.generated.h"

UENUM()
enum class ENKMDialogueEditorConditionType : uint8
{
	GameplayTag,
	GameplayTagQuery
};

UENUM()
enum class ENKMDialogueEditorTextFormat : uint8
{
	Plain,
	RichText
};

USTRUCT()
struct NKMDIALOGUEEDITOR_API FNKMDialogueEditorBranchCase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Branch")
	FName CaseId;

	UPROPERTY(EditAnywhere, Category="Branch")
	ENKMDialogueEditorConditionType ConditionType = ENKMDialogueEditorConditionType::GameplayTag;

	UPROPERTY(EditAnywhere, Category="Branch", meta=(EditCondition="ConditionType == ENKMDialogueEditorConditionType::GameplayTag", EditConditionHides))
	FGameplayTag ConditionTag;

	UPROPERTY(EditAnywhere, Category="Branch|Query", meta=(EditCondition="ConditionType == ENKMDialogueEditorConditionType::GameplayTagQuery", EditConditionHides))
	FGameplayTagContainer AllTags;

	UPROPERTY(EditAnywhere, Category="Branch|Query", meta=(EditCondition="ConditionType == ENKMDialogueEditorConditionType::GameplayTagQuery", EditConditionHides))
	FGameplayTagContainer AnyTags;

	UPROPERTY(EditAnywhere, Category="Branch|Query", meta=(EditCondition="ConditionType == ENKMDialogueEditorConditionType::GameplayTagQuery", EditConditionHides))
	FGameplayTagContainer NoneTags;

	UPROPERTY(EditAnywhere, Category="Branch")
	bool bNegate = false;
};

USTRUCT()
struct NKMDIALOGUEEDITOR_API FNKMDialogueEditorChoice
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Choice")
	FName ChoiceId;

	UPROPERTY(EditAnywhere, Category="Choice")
	FName TextId;

	UPROPERTY(EditAnywhere, Category="Choice", meta=(MultiLine=true))
	FString SourceText;

	UPROPERTY(EditAnywhere, Category="Choice|Format", meta=(TitleProperty="ArgumentName"))
	TArray<FNKMDialogueFormatBinding> FormatBindings;
};

/** Transient graph document. The JSON file remains the only authoring source of truth. */
UCLASS()
class NKMDIALOGUEEDITOR_API UNKMDialogueEdGraph : public UEdGraph
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Dialogue")
	FName DialogueId;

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
class NKMDIALOGUEEDITOR_API UNKMDialogueEdGraphNode : public UEdGraphNode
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
	static FName MakeChoiceTextId(FName NodeId, int32 Suffix);
	static bool TryMigrateLegacyChoiceTextId(FName NodeId, FName TextId, FName& OutMigratedTextId);
	/** Rewrites legacy generated Choice text IDs in one Dialogue JSON string. Unchanged input is returned verbatim. */
	static bool MigrateLegacyChoiceTextIdsInJson(
		const FString& SourceJson,
		FString& OutMigratedJson,
		int32& OutMigratedTextIdCount,
		FString& OutError);

	UPROPERTY(VisibleAnywhere, Category="Node")
	ENKMDialogueNodeType NodeType = ENKMDialogueNodeType::Line;

	UPROPERTY(EditAnywhere, Category="Node")
	FName NodeId;

	UPROPERTY(EditAnywhere, Category="Line", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Line", EditConditionHides))
	FName SpeakerId;

	UPROPERTY(EditAnywhere, Category="Line", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Line", EditConditionHides))
	FName TextId;

	UPROPERTY(EditAnywhere, Category="Line", meta=(MultiLine=true, EditCondition="NodeType == ENKMDialogueNodeType::Line", EditConditionHides))
	FString SourceText;

	UPROPERTY(EditAnywhere, Category="Line|Format", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Line", EditConditionHides, TitleProperty="ArgumentName"))
	TArray<FNKMDialogueFormatBinding> FormatBindings;

	UPROPERTY(EditAnywhere, Category="Line|Presentation", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Line", EditConditionHides, Categories="NKM.Dialogue.Emotion"))
	FGameplayTag EmotionTag;

	UPROPERTY(EditAnywhere, Category="Line|Presentation", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Line", EditConditionHides, Categories="NKM.Dialogue.Presentation"))
	FGameplayTag PresentationCueTag;

	UPROPERTY(EditAnywhere, Category="Line|Presentation", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Line", EditConditionHides, Categories="NKM.Dialogue.Motion.Enter"))
	FGameplayTag EnterMotionTag;

	UPROPERTY(EditAnywhere, Category="Line|Presentation", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Line", EditConditionHides))
	ENKMDialogueEditorTextFormat TextFormat = ENKMDialogueEditorTextFormat::Plain;

	UPROPERTY(EditAnywhere, Category="Line|Voice", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Line", EditConditionHides, AllowedClasses="/Script/Engine.SoundBase"))
	FSoftObjectPath VoiceAsset;

	UPROPERTY(EditAnywhere, Category="Line|Voice", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Line", EditConditionHides, ClampMin="0.0"))
	float MinimumDisplaySeconds = 0.0f;

	/** Ordered automatic routes. The first passing case wins. */
	UPROPERTY(EditAnywhere, Category="Branch", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Branch", EditConditionHides, TitleProperty="CaseId"))
	TArray<FNKMDialogueEditorBranchCase> BranchCases;

	UPROPERTY(EditAnywhere, Category="Choice", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Choice", EditConditionHides, TitleProperty="ChoiceId"))
	TArray<FNKMDialogueEditorChoice> Choices;

	UPROPERTY(EditAnywhere, Category="Action", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Action", EditConditionHides))
	FName ActionId;

	UPROPERTY(EditAnywhere, Category="Action", meta=(EditCondition="NodeType == ENKMDialogueNodeType::Action", EditConditionHides))
	TMap<FName, FName> ActionParameters;

	UPROPERTY(EditAnywhere, Category="SubDialogue", meta=(EditCondition="NodeType == ENKMDialogueNodeType::SubDialogue", EditConditionHides, AllowedClasses="/Script/TerGame.NKMDialogueScriptDataAsset"))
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
	static void SetLocalizationStatus(UNKMDialogueEdGraphNode* Node, const FString& Label, const FLinearColor& Color);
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
class NKMDIALOGUEEDITOR_API UNKMDialogueEdGraphSchema : public UEdGraphSchema
{
	GENERATED_BODY()

public:
	virtual void GetGraphContextActions(FGraphContextMenuBuilder& ContextMenuBuilder) const override;
	virtual const FPinConnectionResponse CanCreateConnection(const UEdGraphPin* A, const UEdGraphPin* B) const override;
	virtual bool TryCreateConnection(UEdGraphPin* A, UEdGraphPin* B) const override;
	virtual bool ShouldHidePinDefaultValue(UEdGraphPin* Pin) const override { return true; }
	virtual FLinearColor GetPinTypeColor(const FEdGraphPinType& PinType) const override;
};
