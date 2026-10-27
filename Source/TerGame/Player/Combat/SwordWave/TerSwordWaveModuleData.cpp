#include "Player/Combat/SwordWave/TerSwordWaveModuleData.h"

#include "Player/Combat/SwordWave/TerGameplayAbility_SwordWave.h"
#include "Player/Combat/SwordWave/TerSwordWaveActor.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSwordWaveModuleData)

UTerSwordWaveModuleData::UTerSwordWaveModuleData()
{
	GrantedAbility = UTerGameplayAbility_SwordWave::StaticClass();
}

TSubclassOf<ATerSwordWaveActor> UTerSwordWaveModuleData::GetProjectileClass(
	const FGameplayTag SwordWaveTag) const
{
	const auto* Class = FindProjectileClass(SwordWaveTag);
	return Class ? Class->Get() : nullptr;
}

const TSoftClassPtr<ATerSwordWaveActor>* UTerSwordWaveModuleData::FindProjectileClass(
	const FGameplayTag SwordWaveTag) const
{
	if (SwordWaveTag == TerSwordWaveTags::Slash_Small) return &SlashSmall;
	if (SwordWaveTag == TerSwordWaveTags::Slash_Medium) return &SlashMedium;
	if (SwordWaveTag == TerSwordWaveTags::Slash_Large) return &SlashLarge;
	if (SwordWaveTag == TerSwordWaveTags::Thrust_Small) return &ThrustSmall;
	if (SwordWaveTag == TerSwordWaveTags::Thrust_Medium) return &ThrustMedium;
	if (SwordWaveTag == TerSwordWaveTags::Thrust_Large) return &ThrustLarge;
	return nullptr;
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
