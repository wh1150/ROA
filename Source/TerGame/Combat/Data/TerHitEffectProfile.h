#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerHitEffectProfile.generated.h"

class UNiagaraSystem;

/** Shared by targets that use the same hit effects. An empty slot plays no effect. */
UCLASS(BlueprintType)
class TERGAME_API UTerHitEffectProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Confirmed attack impacts, spawned in world space along the attack direction. Exact tags only. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects")
	TMap<FGameplayTag, TObjectPtr<UNiagaraSystem>> ByAttackTag;

	UNiagaraSystem* GetTaggedEffect(const FGameplayTag& AttackTag) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects")
	TObjectPtr<UNiagaraSystem> WeakEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects")
	TObjectPtr<UNiagaraSystem> StrongEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects")
	TObjectPtr<UNiagaraSystem> BurstEffect = nullptr;

	UFUNCTION(BlueprintPure, Category="Hit Effects")
	UNiagaraSystem* GetEffect(ETerAttackType AttackType) const;
};
