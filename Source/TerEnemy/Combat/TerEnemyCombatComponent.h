#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimEnums.h"
#include "Combat/Component/TerCombatComponent.h"
#include "TerEnemyCombatComponent.generated.h"

class ATerWalkerCharacter;

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class TERENEMY_API UTerEnemyCombatComponent : public UTerCombatComponent {
	GENERATED_BODY()
	
public:
	UTerEnemyCombatComponent();
	virtual void UninitializeFromAbilitySystem() override;
	virtual void HandleDamageResolved(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	
protected:
	virtual void EnterDeath(const FVector& AttackDirection) override;

	virtual ETerCombatReaction ResolveHitReaction(const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution) const override;
	virtual UAnimMontage* ResolveReactionMontage(ETerCombatReaction Reaction, const FVector& AttackDirection) const override;
	
private:
	void ApplyKnockback(const FVector& AttackDirection);
	void EndKnockback();

	UPROPERTY(EditDefaultsOnly, meta=(ClampMin="0.0", Units="cm"))
	float KnockbackDistance = 60.0f;

	UPROPERTY(EditDefaultsOnly, meta=(ClampMin="0.0", Units="s"))
	float KnockbackDuration = 0.2f;

	uint16 KnockbackRootMotionSourceID = 0;
	TWeakObjectPtr<UAnimInstance> KnockbackAnimInstance;
	TEnumAsByte<ERootMotionMode::Type> PreviousKnockbackRootMotionMode = ERootMotionMode::NoRootMotionExtraction;

	UPROPERTY(EditDefaultsOnly)
	TMap<ETerCombatReaction, FTerCombatReactionMontages> DrawnFalseReactionMontageMap;
};
