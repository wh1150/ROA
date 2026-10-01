#pragma once

#include "Boss/BossBaseCharacter.h"
#include "CrunchBossCharacter.generated.h"

// BP_Boss_Crunch에서 Crunch 메시, AnimBP, 패턴 데이터와 초기 수치를 설정한다.
// Crunch 고유 동작이 생길 때만 이 파생 클래스에 코드를 추가한다.
UCLASS(Blueprintable)
class TERGAME_API ACrunchBossCharacter : public ABossBaseCharacter
{
	GENERATED_BODY()
};
