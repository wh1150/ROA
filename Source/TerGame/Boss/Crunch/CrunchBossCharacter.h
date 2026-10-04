#pragma once

#include "Boss/BossBaseCharacter.h"
#include "CrunchBossCharacter.generated.h"

class UAIHurtboxComponent;

// BP_Boss_Crunch에서 Crunch 메시, AnimBP, 패턴 데이터와 초기 수치를 설정한다.
// 피격 박스의 시작 위치/크기는 Crunch에 맞추고, BP에서 모션에 맞게 조절한다.
UCLASS(Blueprintable)
class TERGAME_API ACrunchBossCharacter : public ABossBaseCharacter
{
	GENERATED_BODY()

public:
	ACrunchBossCharacter();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|Combat")
	TArray<TObjectPtr<UAIHurtboxComponent>> Hurtboxes;
};
