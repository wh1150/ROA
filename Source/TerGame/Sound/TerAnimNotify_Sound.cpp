#include "Sound/TerAnimNotify_Sound.h"

#include "Components/SkeletalMeshComponent.h"
#include "Sound/TerSoundSubsystem.h"

void UTerAnimNotify_Sound::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	if (!MeshComp)
	{
		return;
	}

	UTerSoundSubsystem* Subsystem = UTerSoundSubsystem::Get(MeshComp);
	if (!Subsystem)
	{
		return;
	}

	if (SoundTag.IsValid())
	{
		switch (OutputMode)
		{
		case ETerSoundNotifyMode::PlaySFX:
			Subsystem->Play2D(SoundTag);
			break;
		case ETerSoundNotifyMode::PlaySFXAtLocation:
		{
			const FTransform Transform = SocketName.IsNone()
				? MeshComp->GetComponentTransform() : MeshComp->GetSocketTransform(SocketName);
			Subsystem->PlayAtLocation(SoundTag, Transform.TransformPosition(LocationOffset), MeshComp->GetOwner());
			break;
		}
		case ETerSoundNotifyMode::Attached:
			Subsystem->SpawnAttached(SoundTag, MeshComp, SocketName);
			break;
		}
		return;
	}

	// Existing animation assets keep their serialized settings until their tags are authored.
	if (!Sound)
	{
		return;
	}
	const float PlaybackPitch = bRandomizePitch
		? FMath::FRandRange(FMath::Min(PitchMin, PitchMax), FMath::Max(PitchMin, PitchMax)) : Pitch;
	switch (OutputMode)
	{
	case ETerSoundNotifyMode::PlaySFX:
		Subsystem->PlaySFX(Sound.Get(), Volume, PlaybackPitch, StartTime);
		break;
	case ETerSoundNotifyMode::PlaySFXAtLocation:
	{
		const FTransform Transform = SocketName.IsNone()
			? MeshComp->GetComponentTransform() : MeshComp->GetSocketTransform(SocketName);
		const FVector Location = Transform.TransformPosition(LocationOffset);
		const FRotator Rotation = (Transform.GetRotation() * RotationOffset.Quaternion()).Rotator();
		Subsystem->PlaySFXAtLocation(Sound.Get(), Location, Rotation, Volume, PlaybackPitch, StartTime,
			AttenuationSettings.Get(), ConcurrencySettings.Get());
		break;
	}
	case ETerSoundNotifyMode::Attached:
		break;
	}
}
