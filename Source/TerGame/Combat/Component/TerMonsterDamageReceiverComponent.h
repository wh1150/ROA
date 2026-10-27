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
};
