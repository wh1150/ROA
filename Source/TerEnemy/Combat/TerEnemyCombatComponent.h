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
	virtual void HandleAttackResolved(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution) override;
	virtual void HandleDamageResolved(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	void EndKnockback();
	void NotifyAttackEnd();
	
protected:
	virtual void EnterDeath(const FVector& AttackDirection) override;
	virtual UAnimMontage* ResolveReactionMontage(const FTerCombatReactionResult& Result, const FVector& AttackDirection) const override;
	virtual void AppendReactionPreservedAbilityTags(const FTerCombatReactionResult& Result, FGameplayTagContainer& PreservedAbilities) const override;
	virtual bool PlayReactionAnimation(const FTerCombatReactionResult& Result, const FVector& AttackDirection, const FTerCombatReactionMontages* OneShotMontages = nullptr) override;
	virtual FTerCombatReactionResult ResolveHitReaction(const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution) const override;
	
private:
	void ApplyKnockback(const FVector& AttackDirection);

	UPROPERTY(EditDefaultsOnly, meta=(ClampMin="0.0", Units="cm"))
	float KnockbackDistance = 60.0f;

	UPROPERTY(EditDefaultsOnly, meta=(ClampMin="0.0", Units="s"))
	float KnockbackDuration = 0.2f;

	bool bKnockbackActive = false;
	bool bRootMotionSuppressedByKnockback = false;
	bool bWaitForAttackEnd = false;
	uint16 KnockbackRootMotionSourceID = 0;
	TWeakObjectPtr<UAnimInstance> KnockbackAnimInstance;
	TEnumAsByte<ERootMotionMode::Type> PreviousKnockbackRootMotionMode = ERootMotionMode::NoRootMotionExtraction;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Combat|Reaction", meta=(Categories="Ter.Combat.Reaction"))
	TMap<FGameplayTag, FTerCombatReactionMontages> DrawnFalseReactionStageMontages;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Combat|Reaction")
	TMap<ETerCombatReaction, FTerCombatReactionMontages> DrawnFalseReactionMontageMap;
};
