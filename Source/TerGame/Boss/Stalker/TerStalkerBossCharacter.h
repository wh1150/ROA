#pragma once

#include "Boss/TerBossBaseCharacter.h"
#include "TerStalkerBossCharacter.generated.h"

class UTerGaitStateComponent;
class UBossGunComponent;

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
	virtual void BeginPlay() override;

	// 절차적 걸음 노드가 올리는 다리 상태. 공격 GA가 다리 디딤 여부를 묻는다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|Gait")
	TObjectPtr<UTerGaitStateComponent> GaitState;

	// 포탑 기관총. 몽타주의 Boss Gun Fire 구간이 쏜다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|Gun")
	TObjectPtr<UBossGunComponent> Gun;

private:
	// 경직(장갑 파괴, 경직 몽타주) 동안 몸이 타겟 쪽으로 돌지 않게 이동 컴포넌트의 회전을 끄고, 끝나면 되돌린다.
	// 공격 Ability가 취소되며 회전 설정을 되돌려 놓기 때문에, 그대로 두면 쓰러진 채로 플레이어를 따라 돈다.
	void OnStaggeredTagChanged(const FGameplayTag Tag, int32 Count);

	bool bStaggerRotationLocked = false;
	bool bSavedOrientRotationToMovement = false;
	bool bSavedUseControllerDesiredRotation = false;
};
