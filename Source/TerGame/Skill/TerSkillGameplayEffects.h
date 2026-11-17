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
