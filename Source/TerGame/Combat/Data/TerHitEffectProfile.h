#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "VFX/Hit/TerHitVFXTypes.h"
#include "TerHitEffectProfile.generated.h"

class UNiagaraSystem;

/** Target-owned received-hit effects, selected by the same EffectTag as attack VFX. */
UCLASS(BlueprintType)
class TERGAME_API UTerHitEffectProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 공격 측과 같은 EffectTag에 정확히 일치하는 피격 효과를 사용합니다. 빈 항목은 해당 효과를 끕니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects", meta=(Categories="Ter.VFX.Hit"))
	TMap<FGameplayTag, FTerHitVFXSettings> Effects;

	/** 태그 항목이 없을 때 사용할 피격 효과입니다. 비어 있으면 기존 피격 설정을 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects", meta=(DisplayName="Default Received Effect"))
	FTerHitVFXSettings DefaultEffect;

	/** 빈 태그 항목도 반환하여 해당 태그의 피격 효과를 명시적으로 끌 수 있습니다. */
	const FTerHitVFXSettings* FindEffect(FGameplayTag EffectTag) const;

	/** 기존 DA 호환용 공격 태그 매핑입니다. Effects와 DefaultEffect가 선택되지 않았을 때 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects|Legacy")
	TMap<FGameplayTag, TObjectPtr<UNiagaraSystem>> ByAttackTag;

	UNiagaraSystem* GetTaggedEffect(const FGameplayTag& AttackTag) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects|Legacy")
	TObjectPtr<UNiagaraSystem> WeakEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects|Legacy")
	TObjectPtr<UNiagaraSystem> StrongEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects|Legacy")
	TObjectPtr<UNiagaraSystem> BurstEffect = nullptr;

	/** Uniform effect size. Niagara emitters must apply owner scale to their particle attributes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects|Legacy|Scale", meta=(ClampMin="0.01", UIMin="0.01"))
	float WeakEffectScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects|Legacy|Scale", meta=(ClampMin="0.01", UIMin="0.01"))
	float BurstEffectScale = 1.0f;

	float GetEffectScale(ETerAttackType AttackType) const;

	UFUNCTION(BlueprintPure, Category="Hit Effects")
	UNiagaraSystem* GetEffect(ETerAttackType AttackType) const;
};
