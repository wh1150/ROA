#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIDialogBase.h"
#include "TerConfirmDialogWidget.generated.h"

class UButton;
class UTextBlock;
class UTerKeyHintWidget;

/** Yes/No dialog on the Modal layer. B/Esc cancels, so it is its own back step. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerConfirmDialogWidget : public UTerUIDialogBase
{
	GENERATED_BODY()

public:
	UTerConfirmDialogWidget(const FObjectInitializer& ObjectInitializer);

	virtual void SetupDialog(const FTerUIDialogDescriptor& Descriptor) override;

protected:
	virtual void NativeConstruct() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual bool NativeOnHandleBackAction() override;

	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> HeaderText;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> BodyText;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ConfirmButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> CancelButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerKeyHintWidget> ConfirmHint;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerKeyHintWidget> CancelHint;

private:
	UFUNCTION() void HandleConfirm();
	UFUNCTION() void HandleCancel();
};
