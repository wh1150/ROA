#include "Combat/Component/TerAttackSoundComponent.h"

#include "Sound/TerSoundSubsystem.h"

void UTerAttackSoundComponent::PlaySwingSound(const FVector& Location)
{
	UTerSoundSubsystem* Subsystem = UTerSoundSubsystem::Get(this);
	if (!Subsystem || SwingSounds.IsEmpty())
	{
		return;
	}
	NextSwingIndex %= SwingSounds.Num();
	Subsystem->PlaySFXAtLocationRandomPitch(SwingSounds[NextSwingIndex].Get(), Location);
	NextSwingIndex = (NextSwingIndex + 1) % SwingSounds.Num();
}

void UTerAttackSoundComponent::PlayHitSound(const FVector& Location)
{
	UTerSoundSubsystem* Subsystem = UTerSoundSubsystem::Get(this);
	if (!Subsystem || HitSounds.IsEmpty())
	{
		return;
	}
	NextHitIndex %= HitSounds.Num();
	Subsystem->PlaySFXAtLocationRandomPitch(HitSounds[NextHitIndex].Get(), Location);
	NextHitIndex = (NextHitIndex + 1) % HitSounds.Num();
}
