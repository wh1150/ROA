#include "Sound/TerAnimNotify_Sound.h"

#include "Components/SkeletalMeshComponent.h"
#include "Sound/TerSoundSubsystem.h"

void UTerAnimNotify_Sound::Notify(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	if (!MeshComp || !SoundTag.IsValid())
	{
		return;
	}

	UTerSoundSubsystem* Subsystem = UTerSoundSubsystem::Get(MeshComp);
	if (!Subsystem)
	{
		return;
	}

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
}
