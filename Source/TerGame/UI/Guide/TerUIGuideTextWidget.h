#pragma once

#include "GameFramework/GameplayMessageSubsystem.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerUIGuideTextWidget.generated.h"

class UCommonRichTextBlock;
class UTerKeyHintWidget;
struct FTerUIGuideChangedMessage;

UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerUIGuideTextWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()

public:
	UTerUIGuideTextWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonRichTextBlock> GuideText;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTerKeyHintWidget> NextHint;

private:
	void HandleGuideChanged(FGameplayTag Channel, const FTerUIGuideChangedMessage& Message);
	void RefreshGuideText();

	UFUNCTION()
	void HandleNextHintClicked();

	FGameplayMessageListenerHandle GuideListener;
};
