#include "TerSwordWaveComponent.h"

#include "Character/TerCharacter.h"
#include "Engine/World.h"
#include "Player/Combat/SwordWave/TerSwordWaveActor.h"

UTerSwordWaveComponent::UTerSwordWaveComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

ATerSwordWaveActor* UTerSwordWaveComponent::FireSwordWave(bool bThrust, ETerSwordWaveStrength Strength,
	const FRotator& RotationOffset, const FVector& SpawnOffset)
{
	TSubclassOf<ATerSwordWaveActor> ProjectileClass;
	switch (Strength)
	{
	case ETerSwordWaveStrength::Small:
		ProjectileClass = bThrust ? ThrustSmall : SlashSmall;
		break;
	case ETerSwordWaveStrength::Medium:
		ProjectileClass = bThrust ? ThrustMedium : SlashMedium;
		break;
	case ETerSwordWaveStrength::Large:
		ProjectileClass = bThrust ? ThrustLarge : SlashLarge;
		break;
	}
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UWorld* World = GetWorld();
	if (!Character || !World || !World->IsGameWorld() || !ProjectileClass)
	{
		return nullptr;
	}
	const FRotator Facing(0.0, TerCharacterFacing::GetVisibleFacingYaw(Character), 0.0);
	const FTransform Transform(Facing.Quaternion() * RotationOffset.Quaternion(),
		Character->GetActorLocation() + Facing.RotateVector(SpawnOffset));
	ATerSwordWaveActor* Wave = World->SpawnActorDeferred<ATerSwordWaveActor>(
		ProjectileClass, Transform, Character, Character,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Wave)
	{
		Wave->Initialize(Facing.Vector());
		Wave->FinishSpawning(Transform);
	}
	return Wave;
}
