#pragma once

#include "Components/Button.h"
#include "Dialogue/TerDialoguePresentationController.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerDialogueLetterBoxWidget.generated.h"

class UTextBlock;
class UCommonTextBlock;
class UCommonTextStyle;
class UVerticalBox;
struct FStreamableHandle;

/** A choice button retains the display token with which it was created. */
UCLASS(NotBlueprintable)
class TERGAME_API UTerDialogueLetterBoxChoiceButton : public UButton
{
	GENERATED_BODY()
public:
	void BindChoice(UTerDialoguePresentationController* InController, FGuid InPresentationId, FName InChoiceId);
private:
	UFUNCTION()
	void HandleClicked();
	UPROPERTY(Transient)
	TObjectPtr<UTerDialoguePresentationController> Controller;
	FGuid PresentationId;
	FName ChoiceId;
};

/** Native presentation adapter for the existing CommonUI WBP_LetterBox layout. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerDialogueLetterBoxWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()
public:
	UTerDialogueLetterBoxWidget(const FObjectInitializer& ObjectInitializer);
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue")
	void SetPresentationController(UTerDialoguePresentationController* InController);
	UFUNCTION(BlueprintPure, Category="Ter|Dialogue")
	UTerDialoguePresentationController* GetPresentationController() const { return Controller; }
protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	UPROPERTY(BlueprintReadOnly, Category="Ter|Dialogue", meta=(BindWidget))
	TObjectPtr<UTextBlock> DialogueText;
	UPROPERTY(BlueprintReadOnly, Category="Ter|Dialogue", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DialogueSpeakerName;
	UPROPERTY(BlueprintReadOnly, Category="Ter|Dialogue", meta=(BindWidget))
	TObjectPtr<UVerticalBox> DialogueChoices;
private:
	UFUNCTION()
	void HandlePresentation(const FTerDialoguePresentationState& Data);
	void ResolveChoiceTextStyle();
	void HandleChoiceTextStyleLoaded();
	bool HandleAdvanceInput(bool bRepeat = false);
	void Unbind();
	UPROPERTY(Transient)
	TObjectPtr<UTerDialoguePresentationController> Controller;
	UPROPERTY(Transient)
	FText LastLineText;
	UPROPERTY(Transient)
	FText LastLineSpeakerName;
	UPROPERTY()
	TSubclassOf<UCommonTextStyle> ChoiceTextStyle;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UCommonTextBlock>> ChoiceLabels;
	TSharedPtr<FStreamableHandle> ChoiceTextStyleLoadHandle;
	FGuid DisplayedId;
	bool bConstructed = false;
};
