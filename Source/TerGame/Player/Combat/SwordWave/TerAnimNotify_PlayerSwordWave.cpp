#include "TerAnimNotify_PlayerSwordWave.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/SkeletalMeshComponent.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Attack.h"
#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Serialization/Archive.h"
#include "Serialization/CustomVersion.h"
#include "UObject/PropertyPortFlags.h"

#if WITH_EDITOR
#include "Engine/World.h"
#include "Player/Combat/SwordWave/TerSwordWaveActor.h"
#include "Player/Combat/SwordWave/TerSwordWaveModuleData.h"
#endif

namespace TerSwordWaveNotifyVersion
{
	const FGuid GUID(0xE256ACE0, 0x35EC432B, 0xA527FD24, 0x40F89C6A);
	constexpr int32 GameplayTagSelection = 1;
	constexpr int32 NotifyControlsScars = 2;
	static FCustomVersionRegistration Registration(GUID, NotifyControlsScars, TEXT("TerSwordWaveNotifyVersion"));
}

UTerAnimNotify_PlayerSwordWave::UTerAnimNotify_PlayerSwordWave()
{
	SwordWaveTag = TerSwordWaveTags::Slash_Medium;
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = true;
	PreviewModule = TSoftObjectPtr<UTerSwordWaveModuleData>(
		FSoftObjectPath(TEXT("/Game/Ter/Player/Combat/SwordWave/DA_SwordWaveModule.DA_SwordWaveModule")));
#endif
}

void UTerAnimNotify_PlayerSwordWave::Serialize(FArchive& Ar)
{
	Ar.UsingCustomVersion(TerSwordWaveNotifyVersion::GUID);
	Super::Serialize(Ar);
	if (Ar.IsLoading() && Ar.IsPersistent() && !Ar.IsTransacting() && !(Ar.GetPortFlags() & PPF_Duplicate) &&
		Ar.CustomVer(TerSwordWaveNotifyVersion::GUID) < TerSwordWaveNotifyVersion::GameplayTagSelection)
	{
		switch (Strength)
		{
		case ETerSwordWaveStrength::Small:
			SwordWaveTag = bThrust ? TerSwordWaveTags::Thrust_Small : TerSwordWaveTags::Slash_Small;
			break;
		case ETerSwordWaveStrength::Medium:
			SwordWaveTag = bThrust ? TerSwordWaveTags::Thrust_Medium : TerSwordWaveTags::Slash_Medium;
			break;
		case ETerSwordWaveStrength::Large:
			SwordWaveTag = bThrust ? TerSwordWaveTags::Thrust_Large : TerSwordWaveTags::Slash_Large;
			break;
		default:
			SwordWaveTag = FGameplayTag();
			break;
		}
	}
	if (Ar.IsLoading() && Ar.IsPersistent() && !Ar.IsTransacting() && !(Ar.GetPortFlags() & PPF_Duplicate) &&
		Ar.CustomVer(TerSwordWaveNotifyVersion::GUID) < TerSwordWaveNotifyVersion::NotifyControlsScars)
	{
		// Existing authored waves produced scars only for the large slash preset.
		bLeaveScars = SwordWaveTag == TerSwordWaveTags::Slash_Large;
	}
}

void UTerAnimNotify_PlayerSwordWave::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
#if WITH_EDITOR
	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	if (Owner && World && World->WorldType == EWorldType::EditorPreview)
	{
		// Synchronous authoring loads are confined to the animation preview world.
		const UTerSwordWaveModuleData* Module = PreviewModule.LoadSynchronous();
		if (!Module)
		{
			return;
		}
		const TSoftClassPtr<ATerSwordWaveActor>* Class = Module->FindProjectileClass(SwordWaveTag);
		if (!Class) return;
		const TSubclassOf<ATerSwordWaveActor> ProjectileClass = Class->LoadSynchronous();
		if (!ProjectileClass)
		{
			return;
		}
		const float RootYaw = MeshComp->GetNumBones() > 0
			? MeshComp->GetBoneTransform(0).Rotator().Yaw : MeshComp->GetComponentRotation().Yaw;
		const FRotator Facing(0.0, RootYaw + PreviewFacingYawOffset, 0.0);
		const FVector Origin = MeshComp->GetComponentTransform().TransformPosition(PreviewOriginOffset);
		const FTransform Transform(Facing.Quaternion() * RotationOffset.Quaternion(),
			Origin + Facing.RotateVector(SpawnOffset));
		ATerSwordWaveActor* Wave = World->SpawnActorDeferred<ATerSwordWaveActor>(
			ProjectileClass, Transform, Owner, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Wave)
		{
			Wave->SetFlags(RF_Transient);
			Wave->SetActorEnableCollision(false);
			Wave->Initialize(Facing.Vector(), false);
			Wave->FinishSpawning(Transform);
		}
		return;
	}
#endif
	const UAbilitySystemComponent* ASC = Owner
		? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Owner) : nullptr;
	const auto* Attack = ASC ? Cast<UTerGameplayAbility_Attack>(ASC->GetAnimatingAbility()) : nullptr;
	if (Attack && Attack->IsActive() && Attack->GetActiveBurstSlotUpgradeModule())
	{
		FGameplayEventData Event = Attack->MakeAttackEventData();
		// Shared notify data is read synchronously by the equipped module's passive ability.
		Event.OptionalObject = this;
		Event.OptionalObject2 = Attack->GetActiveBurstSlotUpgradeModule();
		UTerPlayerEventLibrary::SendPlayerGameplayEvent(Owner, TerPlayerEventTags::Attack_SwordWave, Event);
	}
}

FString UTerAnimNotify_PlayerSwordWave::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Sword Wave: %s"), *SwordWaveTag.ToString());
}
