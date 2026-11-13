#include "Player/Combat/SwordWave/TerGameplayAbility_SwordWave.h"

#include "AbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Engine/World.h"
#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Fragment/TerItemFragment_BurstSlotUpgradeModule.h"
#include "Items/TerItemDefinition.h"
#include "Player/Combat/SwordWave/TerAnimNotify_PlayerSwordWave.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Attack.h"
#include "Player/Combat/SwordWave/TerSwordWaveActor.h"
#include "Player/Combat/SwordWave/TerSwordWaveModuleData.h"
#include "Player/Event/TerPlayerEventTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAbility_SwordWave)

UTerGameplayAbility_SwordWave::UTerGameplayAbility_SwordWave()
{
	EventTags.AddTag(TerPlayerEventTags::Attack_SwordWave);
}

bool UTerGameplayAbility_SwordWave::StartScript(FName ItemRowName, FGameplayTag SetTag)
{
	const auto* Equipment = Cast<UTerEquipmentInstance>(GetSourceObject(CurrentSpecHandle, CurrentActorInfo));
	const UTerItemDefinition* Definition = Equipment ? Equipment->GetSourceItemDefinition() : nullptr;
	const auto* Fragment = Definition ? Definition->FindFragment<UTerItemFragment_BurstSlotUpgradeModule>() : nullptr;
	Module = Fragment ? Cast<UTerSwordWaveModuleData>(Fragment->Module.Get()) : nullptr;
	BurstNumber = Equipment ? TerEquipmentSlots::GetBurstNumber(Equipment->GetEquipmentSlot().SlotType) : 0;
	return Module && BurstNumber != 0;
}

void UTerGameplayAbility_SwordWave::GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const
{
	if (Module) Module->GetPreloadAssets(OutPaths);
}

void UTerGameplayAbility_SwordWave::HandleScriptEvent(FGameplayTag EventTag, const FGameplayEventData& Payload)
{
	if (EventTag != TerPlayerEventTags::Attack_SwordWave || Payload.Instigator.Get() != GetScriptAvatar() ||
		Payload.EventMagnitude != BurstNumber || Payload.OptionalObject2.Get() != Module.Get())
	{
		return;
	}
	const auto* Notify = Cast<UTerAnimNotify_PlayerSwordWave>(Payload.OptionalObject.Get());
	ACharacter* Character = Cast<ACharacter>(GetScriptAvatar());
	UWorld* World = GetWorld();
	const UAbilitySystemComponent* ASC = GetScriptASC();
	const auto* Attack = ASC ? Cast<UTerGameplayAbility_Attack>(ASC->GetAnimatingAbility()) : nullptr;
	if (!Notify || !Module || !Character || !Character->HasAuthority() || !World || !World->IsGameWorld() ||
		!Attack || !Attack->IsActive() || Attack->GetActiveBurstSlotUpgradeModule() != Module.Get())
	{
		return;
	}
	const TSubclassOf<ATerSwordWaveActor> ProjectileClass = Module->GetProjectileClass(Notify->SwordWaveTag);
	if (!ProjectileClass)
	{
		return;
	}
	const FRotator Facing(0.0, TerCharacterFacing::GetVisibleFacingYaw(Character), 0.0);
	const FTransform Transform(Facing.Quaternion() * Notify->RotationOffset.Quaternion(),
		Character->GetActorLocation() + Facing.RotateVector(Notify->SpawnOffset));
	ATerSwordWaveActor* Wave = World->SpawnActorDeferred<ATerSwordWaveActor>(
		ProjectileClass, Transform, Character, Character,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Wave)
	{
		Wave->Initialize(Facing.Vector(), Notify->bLeaveScars);
		Wave->FinishSpawning(Transform);
	}
}

void UTerGameplayAbility_SwordWave::StopScript()
{
	Module = nullptr;
	BurstNumber = 0;
}
