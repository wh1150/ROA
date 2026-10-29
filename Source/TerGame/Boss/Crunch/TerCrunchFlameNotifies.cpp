#include "TerCrunchFlameNotifies.h"

#include "TerCrunchBossCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

namespace
{
bool ShouldSpawnCrunchFlame(const USkeletalMeshComponent* MeshComp)
{
	const UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	if (!World)
	{
		return false;
	}
#if WITH_EDITOR
	// Animation editors have no boss attributes; keep the authored VFX previewable.
	if (World->WorldType == EWorldType::EditorPreview)
	{
		return true;
	}
#endif
	const ACrunchBossCharacter* Boss = Cast<ACrunchBossCharacter>(MeshComp->GetOwner());
	return Boss && Boss->IsFlamePunchActive();
}
}

UFXSystemComponent* UTerAnimNotifyState_CrunchFlame::SpawnEffect(
	USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation) const
{
	return ShouldSpawnCrunchFlame(MeshComp) ? Super::SpawnEffect(MeshComp, Animation) : nullptr;
}

UFXSystemComponent* UTerAnimNotify_CrunchFlame::SpawnEffect(
	USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation)
{
	return ShouldSpawnCrunchFlame(MeshComp) ? Super::SpawnEffect(MeshComp, Animation) : nullptr;
}
