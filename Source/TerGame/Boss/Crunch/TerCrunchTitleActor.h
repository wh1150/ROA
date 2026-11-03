#pragma once

#include "Engine/TextRenderActor.h"
#include "UI/Foundation/TerUIEffectTypes.h"
#include "TerCrunchTitleActor.generated.h"

UCLASS(Blueprintable)
class TERGAME_API ATerCrunchTitleActor : public ATextRenderActor
{
	GENERATED_BODY()

public:
	// --- 시퀀서에서 0부터 1까지 키를 주면 현재 프레임의 복호화 상태를 표시한다.
	UFUNCTION(BlueprintCallable, Category="Crunch Title")
	void SetDecodeProgress(float InProgress);

protected:
	// --- 복호화가 완료되었을 때 표시하는 월드 타이틀 원문.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crunch Title")
	FText Title = NSLOCTEXT("TerCrunchTitle", "Title", "CRUNCH");

	// --- 미복원 글자에 사용하는 문자 후보.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crunch Title")
	FString ShuffleCharacters = TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");

	// --- 시퀀서 타이틀 복호화 진행도. 0은 미복원, 1은 원문이다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, BlueprintSetter=SetDecodeProgress,
		Category="Crunch Title", meta=(ClampMin="0", ClampMax="1"))
	float DecodeProgress = 0.0f;

private:
	FTerUITextDecodeCache DecodeCache;
	FString CachedTitle;
	FString CachedCharacters;
	float LastAppliedProgress = -1.0f;
};
