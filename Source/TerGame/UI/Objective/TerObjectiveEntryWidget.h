#pragma once

#include "CoreMinimal.h"
#include "Player/TerPopupObjectiveMessages.h"
#include "UI/TerUIUserWidget.h"
#include "TerObjectiveEntryWidget.generated.h"

class UCommonTextBlock;
class UCommonTextStyle;

// --- 진행도 패널의 한 줄. 제목과 "현재 / 목표" 또는 완료 문구를 표시한다. 목표 횟수가 0이면 횟수를 숨긴다.
UCLASS(Blueprintable)
class TERGAME_API UTerObjectiveEntryWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	void SetObjective(const FTerObjectiveChangedMessage& Objective);

protected:
	// --- 항목은 갱신 때마다 다시 만들어지므로 매번 호출된다. 완료 표시(취소선·반투명)는 BP에서 꾸민다.
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Objective")
	void OnCompletedStyleChanged(bool bCompleted);

	// --- OnCompletedStyleChanged에서 꾸밀 수 있도록 BP에 읽기 전용으로 연다.
	UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> TitleText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> CountText;

	// --- 선택 사항. 비우면 WBP에 지정한 스타일을 그대로 쓴다.
	UPROPERTY(EditDefaultsOnly, Category="Ter|Objective")
	TSubclassOf<UCommonTextStyle> InProgressCountStyle;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Objective")
	TSubclassOf<UCommonTextStyle> CompletedCountStyle;
};
