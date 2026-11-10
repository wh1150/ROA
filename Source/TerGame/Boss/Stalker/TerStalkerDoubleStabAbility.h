#pragma once

#include "Boss/Stalker/TerStalkerLegStabAbility.h"
#include "TerStalkerDoubleStabAbility.generated.h"

// 스토커 앞다리 두 번 찍기. 다리 찍기를 앞다리 둘로 번갈아 쓴다: 첫 찍기는 타겟에 가까운 앞다리,
// 한 번 찍은 뒤 오는 Tracking.Begin 창마다 반대쪽 앞다리로 바꿔 다시 추적/판정한다(몽타주가 그 사이 LegAttack을 0으로 내린다).
// 타겟이 정면 MaxStartAngle 안에 있을 때만 발동하므로 그 밖에서는 패턴 선택 후보에서 빠진다.
// 선딜 회전은 기본 GA의 TrackingTurnSpeed/TrackingMaxAngle(추적 창마다)로 준다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerDoubleStabAbility : public UStalkerLegStabAbility
{
	GENERATED_BODY()

public:
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionallyRelevantTags = nullptr) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	// 시작 허용각: 보스 정면에서 타겟까지 수평 각도가 이보다 크면 발동하지 않는다(90 = 정면 180도).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|DoubleStab", meta=(ClampMin="0", ClampMax="180", Units="deg"))
	float MaxStartAngle = 90.0f;

protected:
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;
	virtual int32 ChooseLeg(const FVector& Goal) const override;
	// 따라 걷기는 첫 찍기에서만 한다.
	virtual bool ShouldFollowTarget() const override { return Super::ShouldFollowTarget() && StrikeIndex == 0; }

	int32 StrikeIndex = 0;   // 지금 찍기 번호(0부터)

private:
	int32 PreviousLeg = INDEX_NONE;   // 직전에 찍은 다리. 다음 찍기가 꽂힐 때 제자리로 돌려보낸다.
};
