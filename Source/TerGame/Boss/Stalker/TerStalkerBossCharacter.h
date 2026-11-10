#pragma once

#include "Boss/TerBossBaseCharacter.h"
#include "TerStalkerBossCharacter.generated.h"

// 6족 보스 스토커(Etasphera37). BP_BossEtasphera37에서 메시, AnimBP, 패턴 데이터와 초기 수치를 설정한다.
// 피격 박스는 메시 공간 기준으로 뼈 길이에 맞춘다. 액터 스케일 2배가 그대로 곱해진다.
UCLASS(Blueprintable)
class TERGAME_API AStalkerBossCharacter : public ABossBaseCharacter
{
	GENERATED_BODY()

public:
	AStalkerBossCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
};
