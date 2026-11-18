#pragma once

#include "Combat/TerTimeTypes.h"
#include "GameplayEffect.h"
#include "GameplayEffectComponent.h"
#include "NativeGameplayTags.h"
#include "TerTimedGameplayEffect.generated.h"

namespace TerTimeTags
{
	/** SetByCaller seconds that override UTerTimedGameplayEffect::Duration.Seconds for one application. */
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Duration);
}

/** Expiry hook owned by UTerTimedGameplayEffect. Not meant to be added to other effects. */
UCLASS(NotBlueprintable, HideDropdown)
class TERGAME_API UTerTimedDurationGameplayEffectComponent : public UGameplayEffectComponent
{
	GENERATED_BODY()

public:
	virtual bool OnActiveGameplayEffectAdded(FActiveGameplayEffectsContainer& ActiveGEContainer,
		FActiveGameplayEffect& ActiveGE) const override;
};

/**
 * Duration effect timed by UTerTimeControlSubsystem instead of the world timer manager.
 * GAS keeps it infinite; the subsystem removes it when the chosen World / Player / Real clock expires.
 * Seconds <= 0 stays until removed. GAS remaining-time queries do not apply; use GetTimeRemaining.
 */
UCLASS()
class TERGAME_API UTerTimedGameplayEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTerTimedGameplayEffect();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Duration")
	FTerTimeValue Duration;

	/** Spec SetByCaller Ter.Time.Data.Duration when present, otherwise Duration.Seconds. */
	float GetDurationSeconds(const FGameplayEffectSpec& Spec) const;

	/** Restarts an active effect's Ter timer from now. False when it has no Ter timer. */
	static bool RestartDuration(const UObject* WorldContext, FActiveGameplayEffectHandle Handle, float Seconds);
	/** Negative when the effect has no Ter timer. */
	static float GetTimeRemaining(const UObject* WorldContext, FActiveGameplayEffectHandle Handle);

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
