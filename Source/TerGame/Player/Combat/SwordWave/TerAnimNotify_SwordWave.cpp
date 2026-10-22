#include "TerAnimNotify_SwordWave.h"

#include "Components/SkeletalMeshComponent.h"
#include "Player/Combat/SwordWave/TerSwordWaveComponent.h"

UTerAnimNotify_SwordWave::UTerAnimNotify_SwordWave()
{
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = false;
#endif
}

void UTerAnimNotify_SwordWave::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	UTerSwordWaveComponent* SwordWave = Owner ? Owner->FindComponentByClass<UTerSwordWaveComponent>() : nullptr;
	if (SwordWave)
	{
		SwordWave->FireSwordWave(bThrust, Strength, RotationOffset, SpawnOffset);
	}
}

FString UTerAnimNotify_SwordWave::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Sword Wave: %s / %s"), bThrust ? TEXT("Thrust") : TEXT("Slash"),
		*UEnum::GetValueAsString(Strength));
}
