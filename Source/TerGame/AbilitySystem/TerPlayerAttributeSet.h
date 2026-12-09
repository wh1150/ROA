#pragma once

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "TerPlayerAttributeSet.generated.h"

#define TER_PLAYER_ATTRIBUTE_ACCESSORS(Name) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(UTerPlayerAttributeSet, Name) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(Name) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(Name) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(Name)

/** Player-only combat attributes, including equipment-driven offense and regenerative armor. */
UCLASS()
class TERGAME_API UTerPlayerAttributeSet : public UTerCharacterAttributeSet
{
	GENERATED_BODY()

public:
	UTerPlayerAttributeSet();
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	/** Equipment budget. Lowering it never removes already committed equipment. */
	UPROPERTY(BlueprintReadOnly, Category="Player", meta=(ToolTip="장비 착용 한도(파워)입니다. 값을 낮춰도 이미 착용한 장비는 해제하지 않습니다."))
	FGameplayAttributeData MaxPower;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(MaxPower)

	UPROPERTY(BlueprintReadOnly, Category="Player", meta=(ToolTip="플레이어 공격력입니다. 데미지 계산의 기본값으로 사용합니다."))
	FGameplayAttributeData AttackPower;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(AttackPower)

	/** 1 is the authored rate; sampled when a Ter Attack Speed notify window begins. */
	UPROPERTY(BlueprintReadOnly, Category="Player|Attack Speed", meta=(ToolTip="공격 속도 배율입니다. 0.5~2 범위로 제한되며, 1이면 원래 속도입니다. Ter Attack Speed 노티파이 구간이 시작될 때 적용합니다."))
	FGameplayAttributeData AttackSpeedMultiplier;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(AttackSpeedMultiplier)

	UPROPERTY(BlueprintReadOnly, Category="Player", meta=(ToolTip="공격의 충격력입니다. 공격 시작 시 히트 값(경직/포이즈 피해) 계산에 사용합니다."))
	FGameplayAttributeData ImpactPower;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(ImpactPower)

	UPROPERTY(BlueprintReadOnly, Category="Player", meta=(ToolTip="현재 실드(재생 장갑) 양입니다. 0~최대 실드 범위로 제한됩니다."))
	FGameplayAttributeData RegenerativeArmor;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(RegenerativeArmor)

	UPROPERTY(BlueprintReadOnly, Category="Player", meta=(ToolTip="최대 실드 양입니다. 실드량 증가 스킬이 이 값을 올립니다."))
	FGameplayAttributeData MaxRegenerativeArmor;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(MaxRegenerativeArmor)

	/** Percentage points of max shield per second added to the combat component's base rate: 10 turns 10%/s into 20%/s. */
	UPROPERTY(BlueprintReadOnly, Category="Player", meta=(ToolTip="실드 재생률 보너스(%p)입니다. 컴뱃 컴포넌트의 기본 재생률(초당 최대 실드 비율)에 더합니다. 10이면 초당 10%가 20%가 됩니다."))
	FGameplayAttributeData RegenerativeArmorRecoveryRateBonusPercent;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(RegenerativeArmorRecoveryRateBonusPercent)

	/** 실드 파괴 후 첫 충전량에 더하는 최대 실드 기준 보너스(%p)다. */
	UPROPERTY(BlueprintReadOnly, Category="Player", meta=(ToolTip="실드 첫 충전량 보너스(%p)입니다. 기본 50%에 20을 더하면 최대 실드의 70%를 충전합니다."))
	FGameplayAttributeData RegenerativeArmorFirstRecoveryBonusPercent;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(RegenerativeArmorFirstRecoveryBonusPercent)

	/** Added to the movement profile maximum; fractional charges are rounded down by the reader. */
	UPROPERTY(BlueprintReadOnly, Category="Player|Dash", meta=(ToolTip="대쉬 최대 횟수 보너스입니다. 무브먼트 프로필의 최대 횟수에 더하며 소수점은 버립니다."))
	FGameplayAttributeData DashMaxChargesBonus;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(DashMaxChargesBonus)

	UPROPERTY(BlueprintReadOnly, Category="Player|Dash", meta=(ToolTip="대쉬 거리 배율입니다. 1이면 원래 거리입니다."))
	FGameplayAttributeData DashDistanceMultiplier;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(DashDistanceMultiplier)

	/** Seconds removed from the movement profile recharge time; the reader keeps at least 0.25 seconds. */
	UPROPERTY(BlueprintReadOnly, Category="Player|Dash", meta=(ToolTip="대쉬 재충전 시간 감소량(초)입니다. 무브먼트 프로필의 재충전 시간에서 빼며, 최소 0.25초는 유지합니다."))
	FGameplayAttributeData DashRechargeTimeReduction;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(DashRechargeTimeReduction)

	/** Seconds of bullet time after the just dodge slow motion; zero disables just dodge. */
	UPROPERTY(BlueprintReadOnly, Category="Player|Dash", meta=(ToolTip="저스트 회피 후 불릿타임(초)입니다. 초기 슬로우 이후 플레이어만 정상 속도로 움직이는 시간이며, 0이면 저스트 회피가 발동하지 않습니다."))
	FGameplayAttributeData JustDodgeBulletTime;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(JustDodgeBulletTime)

	/** Seconds added to the authored guard window at window creation. */
	UPROPERTY(BlueprintReadOnly, Category="Player|Guard", meta=(ToolTip="퍼펙트 가드 판정 시간 보너스(초)입니다. 가드 모션에 설정된 판정 시간에 더합니다."))
	FGameplayAttributeData PerfectGuardDurationBonus;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(PerfectGuardDurationBonus)

	/** 가드 모션에 설정된 기본 판정 시간을 늘리는 비율이다. 20이면 기본 시간의 20%를 추가한다. */
	UPROPERTY(BlueprintReadOnly, Category="Player|Guard", meta=(ToolTip="퍼펙트 가드 기본 판정 시간 증가율(%)입니다. 초 단위 보너스는 비율 적용 후 별도로 더합니다."))
	FGameplayAttributeData PerfectGuardDurationBonusPercent;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(PerfectGuardDurationBonusPercent)

	/** Fractional damage bonuses: 0.2 adds 20 percent to pre-defense damage. */
	UPROPERTY(BlueprintReadOnly, Category="Player|Damage", meta=(ToolTip="일반 적 대상 추가 데미지 비율입니다. 0.2면 방어 계산 전 데미지가 20% 증가합니다."))
	FGameplayAttributeData NormalTargetDamageBonus;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(NormalTargetDamageBonus)

	UPROPERTY(BlueprintReadOnly, Category="Player|Damage", meta=(ToolTip="엘리트 적 대상 추가 데미지 비율입니다. 0.2면 방어 계산 전 데미지가 20% 증가합니다."))
	FGameplayAttributeData EliteTargetDamageBonus;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(EliteTargetDamageBonus)

	UPROPERTY(BlueprintReadOnly, Category="Player|Damage", meta=(ToolTip="보스 대상 추가 데미지 비율입니다. 0.2면 방어 계산 전 데미지가 20% 증가합니다."))
	FGameplayAttributeData BossTargetDamageBonus;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(BossTargetDamageBonus)

	UPROPERTY(BlueprintReadOnly, Category="Player|Damage", meta=(ToolTip="버스트 공격 데미지 증가율(%)입니다. 30이면 버스트 공격의 데미지 배율이 1.3배가 됩니다."))
	FGameplayAttributeData BurstDamageBonusPercent;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(BurstDamageBonusPercent)

	UPROPERTY(BlueprintReadOnly, Category="Player|Potion", meta=(ToolTip="포션 최대 사용 횟수 보너스입니다. 충전 아이템 단계 테이블의 최대 횟수에 더하며 소수점은 버립니다."))
	FGameplayAttributeData PotionMaxChargesBonus;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(PotionMaxChargesBonus)

	UPROPERTY(BlueprintReadOnly, Category="Player|Potion", meta=(ToolTip="포션 회복량 보너스입니다. 충전 아이템 단계 테이블의 회복량에 더합니다."))
	FGameplayAttributeData PotionHealBonus;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(PotionHealBonus)

	UPROPERTY(BlueprintReadOnly, Category="Player", meta=(ToolTip="적 처치 시 회복하는 실드량입니다. 0이면 회복하지 않습니다."))
	FGameplayAttributeData KillShieldRecovery;
	TER_PLAYER_ATTRIBUTE_ACCESSORS(KillShieldRecovery)

private:
	void ClampGearAttribute(const FGameplayAttribute& Attribute, float& NewValue) const;
	void ClampRegenerativeArmor();
};

#undef TER_PLAYER_ATTRIBUTE_ACCESSORS
