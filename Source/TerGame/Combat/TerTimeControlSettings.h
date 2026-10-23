#pragma once

#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "TerTimeControlSettings.generated.h"

UCLASS(Config=Game, defaultconfig, meta=(DisplayName="Ter Time Control Settings"))
class TERGAME_API UTerTimeControlSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTerTimeControlSettings();

	/** Only hits matching these source tags can request hit stop. Empty sources never match. */
	UPROPERTY(Config, EditAnywhere, Category="Hit Stop", meta=(Categories="Ter.Combat.AttackSource"))
	FGameplayTagContainer HitStopAttackSources;

	/** Applied poise damage at which hit stop reaches the maximum multiplier. */
	UPROPERTY(Config, EditAnywhere, Category="Hit Stop", meta=(ClampMin="0.01"))
	float MaxPoiseDamage = 100.0f;

	/** Duration multiplier at zero applied poise damage. */
	UPROPERTY(Config, EditAnywhere, Category="Hit Stop", meta=(ClampMin="0.0"))
	float MinHitStopMultiplier = 1.0f;

	/** Duration multiplier at MaxPoiseDamage or above. Cannot be lower than the minimum multiplier. */
	UPROPERTY(Config, EditAnywhere, Category="Hit Stop", meta=(ClampMin="0.0"))
	float MaxHitStopMultiplier = 2.0f;
};
