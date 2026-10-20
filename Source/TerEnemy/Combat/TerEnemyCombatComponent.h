#pragma once

#include "CoreMinimal.h"
#include "Combat/Component/TerCombatComponent.h"
#include "TerEnemyCombatComponent.generated.h"


UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class TERENEMY_API UTerEnemyCombatComponent : public UTerCombatComponent {
	GENERATED_BODY()
	
public:
	virtual void HandleDamageResolved(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution);

protected:

	virtual UAnimMontage* ResolveReactionMontage(const FTerCombatReactionResult& Result, const FVector& AttackDirection) const;
	
private:
	UPROPERTY(EditDefaultsOnly, Category="Ter|Combat|Reaction", meta=(Categories="Ter.Combat.Reaction"))
	TMap<FGameplayTag, FTerCombatReactionMontages> DrawnFalseReactionStageMontages;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Combat|Reaction")
	TMap<ETerCombatReaction, FTerCombatReactionMontages> DrawnFalseReactionMontageMap;
};
