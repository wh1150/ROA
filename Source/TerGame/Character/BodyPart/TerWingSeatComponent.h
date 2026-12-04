#pragma once

#include "Components/SceneComponent.h"
#include "TerWingSeatComponent.generated.h"

/**
 * 날개 BP에 두는 칼 좌석. WingMesh의 뼈를 Parent Socket으로 지정해 붙이고, 뷰포트에서 위치·회전·크기를 잡는다.
 * 캐릭터의 UTerWingMountComponent가 이 컴포넌트를 칼 앵커로 쓰며, 칼은 원점(가드)에 +Y = 칼날 방향, 이 컴포넌트의 크기로 꽂힌다.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerWingSeatComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat", meta=(ToolTip="이 좌석에 꽂을 무기의 거치 이름입니다(무기 데이터의 StowedTargetSocketName). Stowed_Weapon1 = 카타나, Stowed_Weapon2 = 대검."))
	FName AnchorName;
};
