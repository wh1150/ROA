#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "Animation/AnimLinkableElement.h"
#include "TerMontageEditorLibrary.generated.h"

class UAnimMontage;

// Python/에디터 유틸리티에서 Montage Notify의 세그먼트 연결 방식을 바꾼다. (Notifies 배열은 Python에 노출되지 않는다.)
UCLASS()
class UTerMontageEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// Notify 시작(및 NotifyState 끝)을 현재 시간 기준으로 세그먼트에 다시 연결하고 연결 방식을 바꾼다.
	// Proportional이면 세그먼트 재생 속도를 바꿔도 같은 애니메이션 프레임을 따라간다.
	UFUNCTION(BlueprintCallable, Category="Ter|Animation", meta=(DevelopmentOnly))
	static bool SetNotifyLinkMethod(UAnimMontage* Montage, int32 NotifyIndex, TEnumAsByte<EAnimLinkMethod::Type> LinkMethod);

	UFUNCTION(BlueprintCallable, Category="Ter|Animation", meta=(DevelopmentOnly))
	static int32 GetNotifyCount(UAnimMontage* Montage);

	// Default -> Air -> Land를 연결하고 LiftOff/Land Notify를 갱신한다. 다른 Notify는 유지한다.
	UFUNCTION(BlueprintCallable, Category="Ter|Animation", meta=(DevelopmentOnly))
	static bool SetPrepareNotifies(UAnimMontage* Montage, float LiftOffTime, float LandTime);
};
