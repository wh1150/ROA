#pragma once

#include "UI/TerUIUserWidget.h"
#include "TerRebootWidget.generated.h"

class UCommonTextBlock;
class UCommonTextStyle;
class UVerticalBox;

/** Reboot log presentation hosted by the controller's existing transition cover. */
UCLASS(Abstract, Blueprintable, meta=(DisableNativeTick))
class TERGAME_API UTerRebootWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	UTerRebootWidget(const FObjectInitializer& ObjectInitializer);
	/** Driven by the existing screen fade: 0=covered, 1=world revealed. */
	void SetRebootProgress(float Progress);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Reboot")
	TSubclassOf<UCommonTextStyle> LogTextStyle;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Reboot")
	FLinearColor LogColor = FLinearColor(0.55f, 0.9f, 0.95f, 0.58f);
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Reboot", meta=(MultiLine="true"))
	TArray<FText> LeftLines;
	/** Array order is the reveal order, starting from the bottom. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Reboot", meta=(MultiLine="true"))
	TArray<FText> RightLines;

protected:
	virtual void NativePreConstruct() override;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UVerticalBox> LeftRebootLog;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UVerticalBox> RightRebootLog;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UCommonTextBlock>> LeftRows;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UCommonTextBlock>> RightRows;
};
