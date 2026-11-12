#pragma once

#include "CoreMinimal.h"
#include "Player/TerPopupObjectiveMessages.h"
#include "UI/TerUIUserWidget.h"
#include "TerObjectiveEntryWidget.generated.h"

class UCommonTextBlock;
class UCommonTextStyle;

// --- 진행도 패널의 한 줄. 제목과 "현재 / 목표" 또는 완료 문구를 표시한다.
UCLASS(Blueprintable)
class TERGAME_API UTerObjectiveEntryWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	void SetObjective(const FTerObjectiveChangedMessage& Objective);

protected:
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> TitleText;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> CountText;

	// --- 선택 사항. 비우면 WBP에 지정한 스타일을 그대로 쓴다.
	UPROPERTY(EditDefaultsOnly, Category="Ter|Objective")
	TSubclassOf<UCommonTextStyle> InProgressCountStyle;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Objective")
	TSubclassOf<UCommonTextStyle> CompletedCountStyle;
};
