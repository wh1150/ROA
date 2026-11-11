#pragma once

#include "Combat/Component/TerDamageReceiverComponent.h"
#include "GameplayTagContainer.h"
#include "Combat/Damage/TerDroneParryChain.h"
#include "TerPlayerDamageReceiverComponent.generated.h"

/** Resolves player perfect guard, regenerative-armor guard, and Health distribution. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPlayerDamageReceiverComponent : public UTerDamageReceiverComponent
{
	GENERATED_BODY()

public:
	virtual void UninitializeFromAbilitySystem() override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Damage", meta=(ClampMin="0.0", ClampMax="1.0"))
	float UnguardedArmorDamageRatio = 0.7f;

	/** Guarded damage goes to remaining regenerative armor, or Health when no armor remains. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Damage", meta=(ClampMin="0.0", ClampMax="1.0"))
	float GuardedDamageRatio = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Damage", meta=(ClampMin="0.0"))
	float PerfectGuardPoiseDamage = 30.0f;

	/** Perfect guard counter reaction stage. Unspecified = Light. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Reaction", meta=(Categories="Ter.Combat.Reaction"))
	FGameplayTag PerfectGuardReactionStage;

private:
	FTerDroneParryChain DroneParryChain;
	virtual bool ResolveHitEffectTransform(const FTerGameplayEffectContext& Context,
		const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution, FTransform& OutTransform) const override;

	virtual bool ResolveCombatHit(
		const FTerCombatHitRequest& Request,
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		float IncomingDamage) override;

	void ApplyResolvedAttributeDamage(
		float HealthDamage,
		float RegenerativeArmorDamage,
		FTerDamageResolution& OutResolution) const;
	void ApplyPerfectGuardCounter(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData) const;
};
