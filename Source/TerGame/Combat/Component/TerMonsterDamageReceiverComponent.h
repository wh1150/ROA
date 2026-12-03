#pragma once

#include "Combat/Component/TerDamageReceiverComponent.h"
#include "TerMonsterDamageReceiverComponent.generated.h"

class UBossArmorComponent;

/** Resolves monster guard, armor mitigation/destruction, Health, and Poise damage. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerMonsterDamageReceiverComponent : public UTerDamageReceiverComponent
{
	GENERATED_BODY()

public:
	virtual void InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent) override;
	virtual void UninitializeFromAbilitySystem() override;

	/** 이 HurtBox에 맞은 체력 피해에 곱한다(약점 노출 구간 등). 1이면 해제. */
	void SetHurtBoxDamageMultiplier(const UPrimitiveComponent* HurtBox, float DamageMultiplier);

	/** false면 전투 피격이 소유자의 장갑을 깎지 않는다(장갑은 소유자가 직접 바꾼다). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Armor")
	bool bHitsConsumeArmor = true;

	/** 전투 피격이 장갑을 깎는 양에만 곱한다. 체력 피해와 장갑 피해 감소율은 그대로다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Armor", meta=(ClampMin="0.0"))
	float HitArmorDamageMultiplier = 1.0f;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Guard", meta=(ClampMin="0.0", ClampMax="1.0"))
	float GuardDamageMultiplier = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Guard", meta=(ClampMin="0.0", ClampMax="1.0"))
	float GuardPoiseDamageMultiplier = 0.5f;

private:
	virtual bool ResolveArmorOnlyHit(const FTerCombatHitRequest& Request,
		const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData) override;

	virtual bool ResolveCombatHit(
		const FTerCombatHitRequest& Request,
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		float IncomingDamage) override;

	TWeakObjectPtr<UBossArmorComponent> MonsterArmorComponent;

	TMap<TWeakObjectPtr<const UPrimitiveComponent>, float> HurtBoxMultipliers;
};
