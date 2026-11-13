#include "TransformMotion/TerAnimNotifyState_PlayerWeaponScar.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimNotifyEndDataContext.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Player/Combat/PlayerAttack/TerPlayerAttackComponent.h"
#include "TransformMotion/TerWeaponScarComponent.h"

UTerAnimNotifyState_PlayerWeaponScar::UTerAnimNotifyState_PlayerWeaponScar()
{
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = false;
#endif
}

UTerWeaponScarComponent* UTerAnimNotifyState_PlayerWeaponScar::FindScarComponent(
	USkeletalMeshComponent* MeshComp, USceneComponent*& WeaponMesh) const
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	const UTerPlayerAttackComponent* Trace = Owner ? Owner->FindComponentByClass<UTerPlayerAttackComponent>() : nullptr;
	// This component tracks the Action weapon even when no attack notify is active.
	WeaponMesh = Trace ? Trace->GetWeaponMesh() : nullptr;
	AActor* Weapon = WeaponMesh ? WeaponMesh->GetOwner() : nullptr;
	return Weapon ? Weapon->FindComponentByClass<UTerWeaponScarComponent>() : nullptr;
}

void UTerAnimNotifyState_PlayerWeaponScar::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase*, float, const FAnimNotifyEventReference& EventReference)
{
	USceneComponent* WeaponMesh = nullptr;
	if (UTerWeaponScarComponent* Scar = FindScarComponent(MeshComp, WeaponMesh))
	{
		Scar->BeginNotifyScar(this, MeshComp, WeaponMesh, EventReference);
	}
}

void UTerAnimNotifyState_PlayerWeaponScar::NotifyTick(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase*, float, const FAnimNotifyEventReference& EventReference)
{
	USceneComponent* WeaponMesh = nullptr;
	if (UTerWeaponScarComponent* Scar = FindScarComponent(MeshComp, WeaponMesh))
	{
		Scar->UpdateNotifyScar(this, EventReference);
	}
}

void UTerAnimNotifyState_PlayerWeaponScar::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase*, const FAnimNotifyEventReference& EventReference)
{
	USceneComponent* WeaponMesh = nullptr;
	if (UTerWeaponScarComponent* Scar = FindScarComponent(MeshComp, WeaponMesh))
	{
		Scar->EndNotifyScar(this, EventReference);
	}
}

void UTerAnimNotifyState_PlayerWeaponScar::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyBegin(Payload.SkelMeshComponent, Payload.SequenceAsset,
		Payload.NotifyEvent ? Payload.NotifyEvent->GetDuration() : 0.0f, Reference);
}

void UTerAnimNotifyState_PlayerWeaponScar::BranchingPointNotifyTick(FBranchingPointNotifyPayload& Payload, float FrameDeltaTime)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyTick(Payload.SkelMeshComponent, Payload.SequenceAsset, FrameDeltaTime, Reference);
}

void UTerAnimNotifyState_PlayerWeaponScar::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	Reference.AddContextData<UE::Anim::FAnimNotifyEndDataContext>(Payload.bReachedEnd);
	NotifyEnd(Payload.SkelMeshComponent, Payload.SequenceAsset, Reference);
}
