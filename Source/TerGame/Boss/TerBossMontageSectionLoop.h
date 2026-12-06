#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class UAnimInstance;
class UAnimMontage;

// 재생 중인 몽타주의 한 섹션을 정한 횟수만큼 반복한 뒤, 시간 순으로 다음 섹션으로 흘려보낸다(스토커 다리 파괴 기믹:
// 넘어져 버둥대기, 발악 패턴의 박힌 채 버둥대기). 반복 횟수는 재생 위치가 섹션 처음으로 되감긴 횟수로 세므로
// 히트스톱/시간 배율에도 어긋나지 않는다. 몽타주가 재생된 뒤 Begin, 재생하는 동안 매 프레임 Update를 부른다.
struct TERGAME_API FBossMontageSectionLoop
{
	// LoopSection이 몽타주에 없으면 아무것도 하지 않고 false. Count는 1 이상(1 = 한 번 재생하고 넘어감).
	bool Begin(UAnimInstance* AnimInstance, const UAnimMontage* Montage, FName LoopSection, int32 Count);
	void Update();
	void Reset();
	bool IsLooping() const { return bLooping; }

private:
	TWeakObjectPtr<UAnimInstance> Anim;
	TWeakObjectPtr<const UAnimMontage> Montage;
	FName Loop;
	FName Exit;
	int32 PassesLeft = 0;
	float LastPosition = -1.0f;
	bool bLooping = false;
};
