#pragma once

#include "Components/SceneComponent.h"
#include "TerWingFxPointComponent.generated.h"

/**
 * 날개 BP에 두는 블레이드 VFX 위치. 블레이드 뼈를 Parent Socket으로 지정해 붙이고 뷰포트에서 위치·회전·크기를 잡는다.
 * 뮤리엘 AnimInstance가 차지·충전 완료·발사·대시 VFX를 이 컴포넌트에 붙여(크기 포함) 재생한다.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerWingFxPointComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing FX", meta=(ToolTip="켜면 큰 블레이드(A·D) 효과를, 끄면 작은 블레이드(B·C) 효과를 이 위치에 재생합니다."))
	bool bLargeBlade = true;
};
