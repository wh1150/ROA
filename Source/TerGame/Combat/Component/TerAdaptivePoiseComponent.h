#pragma once

#include "Combat/Component/TerPoiseComponent.h"
#include "TerAdaptivePoiseComponent.generated.h"

/** General-monster Poise adaptation. Attribute values remain owned by the ASC. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerAdaptivePoiseComponent : public UTerPoiseComponent
{
	GENERATED_BODY()

public:
	UTerAdaptivePoiseComponent();

	UFUNCTION(BlueprintPure, Category="Ter|Combat|Poise|Adaptive")
	int32 GetAdaptivePoiseStackCount() const;

protected:
	virtual void OnPoiseBroken(UAbilitySystemComponent* AbilitySystem) override;
	virtual void OnAbilitySystemUninitializing(UAbilitySystemComponent* AbilitySystem) override;

	/** Fixed MaxPoise increase per break, rather than a percentage of the base value. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Poise|Adaptive", meta=(ClampMin="0.0"))
	float PoiseIncreasePerStack = 10.0f;

	/** Seconds since the last break; independent of the last-hit RecoveryDelay. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Poise|Adaptive", meta=(ClampMin="0.01"))
	float StackResetDelay = 2.0f;

private:
	void ResetAdaptivePoise();

	TWeakObjectPtr<UAbilitySystemComponent> BonusAbilitySystem;
	FActiveGameplayEffectHandle BonusEffectHandle;
	FTimerHandle StackResetTimerHandle;
	int32 AdaptivePoiseStackCount = 0;
	uint32 ResetGeneration = 0;
};
