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

	// 임시 경직: StaggerAbilityClass(경직 몽타주)가 없을 때 경직이 이 시간 뒤 끝난다. 그동안 보스는 제자리에 멈춘다.
	// 경직 Ability를 지정하면 쓰이지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Stagger", meta=(ClampMin="0.1", Units="s"))
	float FallbackStaggerDuration = 3.0f;

protected:
	virtual void BeginPlay() override;
	// 절차적 걸음 노드가 올리는 다리 상태. 공격 GA가 다리 디딤 여부를 묻는다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|Gait")
	TObjectPtr<UTerGaitStateComponent> GaitState;

	// 포탑 기관총. 몽타주의 Boss Gun Fire 구간이 쏜다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|Gun")
	TObjectPtr<UBossGunComponent> Gun;

private:
	void OnStaggeredTagChanged(const FGameplayTag Tag, int32 Count);

	FTimerHandle FallbackStaggerTimer;
};
