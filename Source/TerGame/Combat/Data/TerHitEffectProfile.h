#pragma once

#include "Engine/DataAsset.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerHitEffectProfile.generated.h"

class UNiagaraSystem;

/** Shared by targets that use the same hit effects. An empty slot plays no effect. */
UCLASS(BlueprintType)
class TERGAME_API UTerHitEffectProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects")
	TObjectPtr<UNiagaraSystem> WeakEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects")
	TObjectPtr<UNiagaraSystem> StrongEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects")
	TObjectPtr<UNiagaraSystem> BurstEffect = nullptr;

	UFUNCTION(BlueprintPure, Category="Hit Effects")
	UNiagaraSystem* GetEffect(ETerAttackType AttackType) const;
};
