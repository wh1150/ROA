#include "TransformMotion/TerAnimNotifyState_WeaponTrail.h"

#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#if WITH_EDITOR
#include "TransformMotion/TerPresentationActor.h"
#include "TransformMotion/TerWeaponTrailPreviewComponent.h"
#endif

UTerAnimNotifyState_WeaponTrail::UTerAnimNotifyState_WeaponTrail()
{
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = true;
#endif
}

void UTerAnimNotifyState_WeaponTrail::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase*,
	float, const FAnimNotifyEventReference& EventReference)
{
#if WITH_EDITOR
	if (MeshComp && MeshComp->GetWorld() && MeshComp->GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		AActor* Owner = MeshComp->GetOwner();
		if (!Owner || !PreviewWeaponClass)
		{
			return;
		}
		UTerWeaponTrailPreviewComponent* Preview = Owner->FindComponentByClass<UTerWeaponTrailPreviewComponent>();
		if (!Preview)
		{
			Preview = NewObject<UTerWeaponTrailPreviewComponent>(Owner, NAME_None, RF_Transient);
			Preview->RegisterComponent();
		}
		Preview->BeginPreview(MeshComp, EventReference, PreviewWeaponClass, PreviewAttachSocket, OverrideSystem);
		return;
	}
#endif
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerWeaponPresentationComponent* Presentation = Owner ? Owner->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr)
	{
		Presentation->StartNotifyTrail(MeshComp, EventReference, OverrideSystem);
	}
}

void UTerAnimNotifyState_WeaponTrail::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase*,
	float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
#if WITH_EDITOR
	if (MeshComp && MeshComp->GetWorld() && MeshComp->GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		if (AActor* Owner = MeshComp->GetOwner())
		{
			if (UTerWeaponTrailPreviewComponent* Preview = Owner->FindComponentByClass<UTerWeaponTrailPreviewComponent>())
			{
				Preview->UpdatePreview(MeshComp, this, EventReference, FrameDeltaTime);
			}
		}
		return;
	}
#endif
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerWeaponPresentationComponent* Presentation = Owner ? Owner->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr)
	{
		Presentation->UpdateNotifyTrail(MeshComp, this, EventReference, FrameDeltaTime);
	}
}

void UTerAnimNotifyState_WeaponTrail::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase*,
	const FAnimNotifyEventReference& EventReference)
{
#if WITH_EDITOR
	if (MeshComp && MeshComp->GetWorld() && MeshComp->GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		if (AActor* Owner = MeshComp->GetOwner())
		{
			if (UTerWeaponTrailPreviewComponent* Preview = Owner->FindComponentByClass<UTerWeaponTrailPreviewComponent>())
			{
				Preview->EndPreview(MeshComp, this, EventReference);
			}
		}
		return;
	}
#endif
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerWeaponPresentationComponent* Presentation = Owner ? Owner->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr)
	{
		Presentation->EndNotifyTrail(MeshComp, this, EventReference);
	}
}

void UTerAnimNotifyState_WeaponTrail::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyBegin(Payload.SkelMeshComponent, Payload.SequenceAsset,
		Payload.NotifyEvent ? Payload.NotifyEvent->GetDuration() : 0.0f, Reference);
}

void UTerAnimNotifyState_WeaponTrail::BranchingPointNotifyTick(FBranchingPointNotifyPayload& Payload, float FrameDeltaTime)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyTick(Payload.SkelMeshComponent, Payload.SequenceAsset, FrameDeltaTime, Reference);
}

void UTerAnimNotifyState_WeaponTrail::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyEnd(Payload.SkelMeshComponent, Payload.SequenceAsset, Reference);
}

FString UTerAnimNotifyState_WeaponTrail::GetNotifyName_Implementation() const
{
	return TEXT("Ter Weapon Trail");
}
