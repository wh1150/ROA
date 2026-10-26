#include "Player/Combat/SwordWave/TerSwordWaveModuleData.h"

#include "Player/Combat/SwordWave/TerGameplayAbility_SwordWave.h"
#include "Player/Combat/SwordWave/TerSwordWaveActor.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSwordWaveModuleData)

UTerSwordWaveModuleData::UTerSwordWaveModuleData()
{
	GrantedAbility = UTerGameplayAbility_SwordWave::StaticClass();
}

TSubclassOf<ATerSwordWaveActor> UTerSwordWaveModuleData::GetProjectileClass(
	const bool bThrust, const ETerSwordWaveStrength Strength) const
{
	switch (Strength)
	{
	case ETerSwordWaveStrength::Small:
		return (bThrust ? ThrustSmall : SlashSmall).Get();
	case ETerSwordWaveStrength::Medium:
		return (bThrust ? ThrustMedium : SlashMedium).Get();
	case ETerSwordWaveStrength::Large:
		return (bThrust ? ThrustLarge : SlashLarge).Get();
	default:
		return nullptr;
	}
}

void UTerSwordWaveModuleData::GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const
{
	const TSoftClassPtr<ATerSwordWaveActor>* Classes[] = {
		&SlashSmall, &SlashMedium, &SlashLarge, &ThrustSmall, &ThrustMedium, &ThrustLarge
	};
	for (const auto* Class : Classes)
	{
		if (!Class->IsNull()) OutPaths.AddUnique(Class->ToSoftObjectPath());
	}
}
