#pragma once

#include "GameplayEffect.h"
#include "TerSkillGameplayEffects.generated.h"

/**
 * 입력 수치를 받는 스킬 효과의 기반 클래스다. ParameterOrder에 시트 수치가 대응할 SetByCaller 태그를 순서대로 지정한다.
 * 예를 들어 "1, 0, 2"는 ParameterOrder[0], [1], [2]에 각각 전달된다.
 */
UCLASS(Abstract)
class TERGAME_API UTerSkillGameplayEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	/** 이 효과의 모디파이어에서 사용하는 SetByCaller 태그를 빠짐없이, 중복 없이 한 번씩 지정한다. */
	UPROPERTY(EditDefaultsOnly, Category="Skill", meta=(Categories="Ter.Skill.Data"))
	TArray<FGameplayTag> ParameterOrder;

	/** 일반 모디파이어와 실행 모디파이어에서 태그 기반 SetByCaller 입력을 수집한다. */
	static bool CollectSetByCallerTags(const UGameplayEffect& Effect, FGameplayTagContainer& OutTags, FString& OutError);

	/** 효과의 입력 순서를 반환한다. 스킬 효과는 ParameterOrder를 사용하고, 입력이 없는 효과는 빈 배열을 반환한다. */
	static bool GetParameterOrder(TSubclassOf<UGameplayEffect> EffectClass, TArray<FGameplayTag>& OutOrder, FString& OutError);

	bool ValidateParameterOrder(FString& OutError) const;

	/** 스킬을 새로 습득한 직후 한 번 호출한다. 저장 데이터 복원으로 효과를 재적용할 때는 호출하지 않는다. */
	virtual void OnSkillLearned(UAbilitySystemComponent& AbilitySystem) const {}

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};

/** 최대 대쉬 횟수를 늘린다. 파라미터: {0} 추가 횟수. */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillDashCharge : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillDashCharge();
};

/** 저스트 회피 불릿타임을 늘린다. 합계가 0초보다 커야 저스트 회피가 활성화된다. 파라미터: {0} 추가 시간(초). */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillJustDodgeBulletTime : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillJustDodgeBulletTime();
};

/** 퍼펙트 가드 기본 판정 시간을 늘린다. 파라미터: {0} 증가율(%). */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillPerfectGuardDuration : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillPerfectGuardDuration();
};

/** 초당 최대 실드 대비 재생률에 보너스를 더한다. 파라미터: {0} 추가 재생률(%p). */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillShieldRecoveryRate : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillShieldRecoveryRate();
};

/** 최대 전력량(장비 착용 한도)을 늘린다. 파라미터: {0} 추가 전력량. */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillMaxPower : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillMaxPower();
};

/** 실드 첫 충전량에 최대 실드 기준 보너스를 더한다. 파라미터: {0} 추가 충전 비율(%p). */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillShieldFirstRecovery : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillShieldFirstRecovery();
};

/** 최대 실드를 늘린다. 파라미터: {0} 추가 실드량. */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillMaxShield : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillMaxShield();
};

/** 최대 체력을 늘린다. 현재 체력은 늘리지 않는다. 파라미터: {0} 추가 체력. */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillMaxHealth : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillMaxHealth();
};

/** 공격력을 늘린다. 파라미터: {0} 추가 공격력. */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillAttackPower : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillAttackPower();
};

/** 버스트 공격 데미지를 늘린다. 파라미터: {0} 증가율(%). */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillBurstDamage : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillBurstDamage();
};

/** 포션(충전 아이템) 최대 사용 횟수를 늘린다. 습득 시 현재 횟수도 같은 만큼 늘어난다. 파라미터: {0} 추가 횟수. */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillPotionCharge : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillPotionCharge();
};

/** 포션(충전 아이템) 회복량을 늘린다. 파라미터: {0} 추가 회복량. */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillPotionHeal : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillPotionHeal();
};

/** 대쉬 거리 배율에 곱한다. 장비 보정과 함께 써도 비율이 유지된다. 파라미터: {0} 배율. */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillDashDistance : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillDashDistance();
};

/** 대쉬 재충전 시간을 줄인다. 최소 0.25초는 유지한다. 파라미터: {0} 감소 시간(초). */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillDashRechargeTime : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillDashRechargeTime();
};

/** 적 처치 시 실드를 회복한다. 파라미터: {0} 회복량. */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillKillShieldRecovery : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillKillShieldRecovery();
};

/** 충격력(포이즈 피해 기본값)을 늘린다. 파라미터: {0} 추가 충격력. */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillImpactPower : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillImpactPower();
};

/**
 * 공통 해금 효과다. 자체 수치 변경은 없으며, LearnSkill에서 효과 스펙에 해당 스킬 태그를 부여한다.
 * 해금 스킬은 이 클래스를 사용하고, 게임 로직에서 스킬 태그(예: Ter.Skill.Burst.Unlock2)를 확인한다.
 */
UCLASS()
class TERGAME_API UTerGameplayEffect_SkillUnlock : public UTerSkillGameplayEffect
{
	GENERATED_BODY()

public:
	UTerGameplayEffect_SkillUnlock();
};
