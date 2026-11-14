#pragma once

#include "CoreMinimal.h"
#include "Components/Button.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "UI/TerUIActivatableWidget.h"
#include "UI/TerUIDialogBase.h"
#include "TerSaveSlotPopupWidget.generated.h"

class UTextBlock;
class UVerticalBox;
class UTerConfirmDialogWidget;
class UTerKeyHintWidget;
struct FTerSaveOperationCompletedMessage;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerSaveSlotPopupClosed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerSaveSlotClicked, int32, SlotIndex);

/** Focusable slot button that reports its manual slot index. */
UCLASS()
class TERGAME_API UTerSaveSlotButton : public UButton
{
	GENERATED_BODY()
public:
	UTerSaveSlotButton(const FObjectInitializer& ObjectInitializer);
	UPROPERTY() int32 SlotIndex = INDEX_NONE;
	UPROPERTY(BlueprintAssignable) FTerSaveSlotClicked OnSlotClicked;
private:
	UFUNCTION() void HandleClicked();
};

/** Manual save slots 1..10 for saving or loading, with a confirmation step before overwriting or loading. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerSaveSlotPopupWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()

public:
	UTerSaveSlotPopupWidget(const FObjectInitializer& ObjectInitializer);

	/** True lists slots for saving, false for loading. Call right after pushing the widget. */
	void SetupSlots(bool bInSaveMode);
	void ShowLoadFailure(int32 SlotIndex);

	UFUNCTION(BlueprintCallable, Category="Ter|SaveSlots")
	void ClosePopup();

	UPROPERTY(BlueprintAssignable, Category="Ter|SaveSlots")
	FTerSaveSlotPopupClosed OnClosed;

	UPROPERTY(EditDefaultsOnly, Category="Ter|SaveSlots")
	TSubclassOf<UTerConfirmDialogWidget> ConfirmDialogClass;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual bool NativeOnHandleBackAction() override;

	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> PopupTitle;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UVerticalBox> SlotList;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTerKeyHintWidget> BackHint;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTerKeyHintWidget> ConfirmHint;

private:
	void RebuildSlots();
	UFUNCTION()
	void HandleKeyHintConfirm();
	void RequestSlotAction(int32 SlotIndex);
	void ExecuteSlotAction(int32 SlotIndex);
	void HandleSaveMessage(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message);
	UFUNCTION() void HandleSlotClicked(int32 SlotIndex);
	UFUNCTION() void HandleConfirmResult(ETerUIDialogResult Result);

	UPROPERTY(Transient) TArray<TObjectPtr<UTerSaveSlotButton>> SlotButtons;
	UPROPERTY(Transient) TObjectPtr<UTerConfirmDialogWidget> PendingDialog;
	int32 PendingSlotIndex = INDEX_NONE;
	bool bSaveMode = true;
	FGameplayMessageListenerHandle SaveListener;
	FGameplayMessageListenerHandle LoadListener;
};
