#pragma once

#include "Boss/TerBossBaseCharacter.h"
#include "TerStalkerBossCharacter.generated.h"

class UTerGaitStateComponent;

// 6족 보스 스토커(Etasphera37). BP_BossEtasphera37에서 메시, AnimBP, 패턴 데이터와 초기 수치를 설정한다.
// 피격 박스는 메시 공간 기준으로 뼈 길이에 맞춘다. 액터 스케일 2배가 그대로 곱해진다.
UCLASS(Blueprintable)
class TERGAME_API AStalkerBossCharacter : public ABossBaseCharacter
{
	GENERATED_BODY()

public:
	AStalkerBossCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UTerGaitStateComponent* GetGaitState() const { return GaitState; }

protected:
	// 절차적 걸음 노드가 올리는 다리 상태. 공격 GA가 다리 디딤 여부를 묻는다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|Gait")
	TObjectPtr<UTerGaitStateComponent> GaitState;
};
