#include "Combat/Component/TerAttackSoundComponent.h"

#include "Sound/TerSoundSubsystem.h"

void UTerAttackSoundComponent::PlaySwingSound(const FVector& Location)
{
	UTerSoundSubsystem* Subsystem = UTerSoundSubsystem::Get(this);
	if (!Subsystem || !SwingSoundTag.IsValid())
	{
		return;
	}
	Subsystem->PlayAtLocation(SwingSoundTag, Location, GetOwner());
}

void UTerAttackSoundComponent::PlayHitSound(const FVector& Location)
{
	UTerSoundSubsystem* Subsystem = UTerSoundSubsystem::Get(this);
	if (!Subsystem || !HitSoundTag.IsValid())
	{
		return;
	}
	Subsystem->PlayAtLocation(HitSoundTag, Location, GetOwner());
}
