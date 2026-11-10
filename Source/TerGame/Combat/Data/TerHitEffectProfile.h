#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "VFX/Hit/TerHitVFXTypes.h"
#include "TerHitEffectProfile.generated.h"

/** Target-owned received-hit effects, selected by the same EffectTag as attack VFX. */
UCLASS(BlueprintType, meta=(DisplayName="Hit VFX Profile"))
class TERGAME_API UTerHitEffectProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 공격 측과 같은 EffectTag에 정확히 일치하는 피격 효과를 사용합니다. 빈 항목은 해당 효과를 끕니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects", meta=(Categories="Ter.VFX.Hit"))
	TMap<FGameplayTag, FTerHitVFXSettings> Effects;

	/** 태그 항목이 없을 때 사용할 피격 효과입니다. 비어 있으면 피격 효과를 생성하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit Effects", meta=(DisplayName="Default Received Effect"))
	FTerHitVFXSettings DefaultEffect;

	/** 빈 태그 항목도 반환하여 해당 태그의 피격 효과를 명시적으로 끌 수 있습니다. */
	const FTerHitVFXSettings* FindEffect(FGameplayTag EffectTag) const;
};
