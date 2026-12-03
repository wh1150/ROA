#pragma once

#include "Engine/DataAsset.h"
#include "VFX/Hit/TerSurfaceHitProfile.h"
#include "VFX/Hit/TerHitVFXTypes.h"
#include "TerAttackVFXProfile.generated.h"

/** 무기와 공격 Notify에서 사용하는 공격 측 타격·스크래치 효과 모음입니다. */
UCLASS(BlueprintType)
class TERGAME_API UTerAttackVFXProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 태그가 없을 때 사용할 기본 효과 묶음입니다. 모든 시스템이 비어 있으면 기본 설정이 없는 것으로 처리합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX")
	FTerHitVFXEntry DefaultEffect;

	/** 정확히 일치하는 태그의 효과 묶음을 사용합니다. 빈 항목을 등록하면 해당 태그의 효과를 생성하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(Categories="Ter.VFX.Hit"))
	TMap<FGameplayTag, FTerHitVFXEntry> Effects;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX|Environment")
	TObjectPtr<UTerSurfaceHitProfile> SurfaceHitProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX|Environment")
	ETerSurfaceHitWeapon SurfaceHitWeapon = ETerSurfaceHitWeapon::Katana;

	static const FTerHitVFXEntry* ResolveEffect(FGameplayTag EffectTag,
		const UTerAttackVFXProfile* DefaultProfile, const UTerAttackVFXProfile* OverrideProfile = nullptr);
};
