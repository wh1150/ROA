#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerShieldHitVFXProfile.generated.h"

/** Shield impact presentation for one attack. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerShieldHitVFXSettings
{
	GENERATED_BODY()

	/** Multiplier applied to the shield MI's authored Hit_Radius. 1 keeps the authored size. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shield Hit", meta=(ClampMin="0.0"))
	float HitRadiusScale = 1.0f;
};

/**
 * Shield impact presentation by attack.
 * Lookup: exact AttackTag -> parent tags (e.g. Ter.Attack.Crunch) -> AttackType (player attacks) -> default.
 */
UCLASS(BlueprintType)
class TERGAME_API UTerShieldHitVFXProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Monster/boss attacks, e.g. Ter.Attack.Crunch.Punch. A parent tag acts as that boss's default. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shield Hit", meta=(Categories="Ter.Attack"))
	TMap<FGameplayTag, FTerShieldHitVFXSettings> ByAttackTag;

	/** Player attacks (Weak / Strong / Burst). Used only when no AttackTag entry matches. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shield Hit")
	TMap<ETerAttackType, FTerShieldHitVFXSettings> ByAttackType;

	const FTerShieldHitVFXSettings& GetSettings(const FGameplayTag& AttackTag, ETerAttackType AttackType) const;

	UFUNCTION(BlueprintPure, Category="Shield Hit")
	float GetHitRadiusScale(FGameplayTag AttackTag, ETerAttackType AttackType) const
	{
		return GetSettings(AttackTag, AttackType).HitRadiusScale;
	}
};
