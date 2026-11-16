#include "TerAnimNotifyState_PlayerAttack.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifyEndDataContext.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Attack.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "TerPlayerAttackComponent.h"
#include "Player/Combat/AttackTrace/TerAttackTraceData.h"
#include "TransformMotion/TerAnimNotifyState_PlayerWeaponScar.h"

UTerAnimNotifyState_PlayerAttack::UTerAnimNotifyState_PlayerAttack()
{
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = true;
#endif
}

UTerPlayerAttackComponent* UTerAnimNotifyState_PlayerAttack::FindTraceComponent(USkeletalMeshComponent* MeshComp) const
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	return Owner ? Owner->FindComponentByClass<UTerPlayerAttackComponent>() : nullptr;
}

void UTerAnimNotifyState_PlayerAttack::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerCharacterMovementComponent* Movement = Owner ? Owner->FindComponentByClass<UTerCharacterMovementComponent>() : nullptr)
	{
		Movement->EndAttackRotation();
	}
	if (!MeshComp || !MeshComp->GetOwner())
	{
		return;
	}
	UTerPlayerAttackComponent* Component = FindTraceComponent(MeshComp);
	if (UWorld* World = MeshComp->GetWorld(); World && World->IsGameWorld())
	{
		FGameplayEventData Event;
		if (const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Owner))
		{
			if (const auto* Attack = Cast<UTerGameplayAbility_Attack>(ASC->GetAnimatingAbility()))
			{
				Event = Attack->MakeAttackEventData();
			}
		}
		Event.Instigator = Owner;
		UTerPlayerEventLibrary::SendPlayerGameplayEvent(Owner, TerPlayerEventTags::Attack_Timing, Event);
	}

	FTerPlayerAttackRequest Request;
	Request.Shape = Shape;
	Request.AreaTransform = AreaTransform;
	Request.BoxSize = BoxSize;
	Request.SphereRadius = SphereRadius;
	Request.TraceData = TraceData;
	Request.Source = this;
	Request.AnimationMesh = MeshComp;
	Request.Animation = Animation;
	Request.EventReference = EventReference;
	Request.BaseOffset = BaseOffset;
	Request.TipOffset = TipOffset;
	Request.DamageMultiplier = DamageMultiplier;
	Request.PoiseMultiplier = PoiseMultiplier;
	Request.ReactionStageOverride = ReactionStageOverride;
	Request.HitStopOverride = HitStopOverride;
	Request.HitVFX = HitVFX;
	Request.ScarMaterial = ScarMaterial;
	// A dedicated scar state owns the entire animation, including gaps outside its window.
	const auto HasScarState = [](const UAnimSequenceBase* Asset)
	{
		if (!Asset) return false;
		for (const FAnimNotifyEvent& Event : Asset->Notifies)
		{
			if (Event.NotifyStateClass && Event.NotifyStateClass->IsA<UTerAnimNotifyState_PlayerWeaponScar>()) return true;
		}
		return false;
	};
	Request.bSuppressScar = HasScarState(Animation);
	if (const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
		Context && !Request.bSuppressScar)
	{
		UAnimInstance* AnimInstance = MeshComp->GetAnimInstance();
		const FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetMontageInstanceForID(Context->MontageInstanceID) : nullptr;
		Request.bSuppressScar = Instance && HasScarState(Instance->Montage);
	}
	if (Shape == ETerPlayerAttackShape::WeaponTrace && !TraceData)
	{
#if !UE_BUILD_SHIPPING
		if (Component)
		{
			Component->StartTrace(Request);
		}
#endif
		return;
	}
#if WITH_EDITOR
	if (MeshComp->GetWorld() && MeshComp->GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		if (!Component)
		{
			Component = NewObject<UTerPlayerAttackComponent>(MeshComp->GetOwner(), NAME_None, RF_Transient);
			Component->RegisterComponent();
		}
		if (Component->IsTracing())
		{
			Component->StartTrace(Request);
			return;
		}
		Component->DebugSettings = DebugSettings;
		if (Shape != ETerPlayerAttackShape::WeaponTrace)
		{
			Component->StartTrace(Request);
			return;
		}
		UMeshComponent* PreviewWeapon = nullptr;
		TArray<USceneComponent*> Children;
		MeshComp->GetChildrenComponents(false, Children);
		for (USceneComponent* Child : Children)
		{
			UMeshComponent* Mesh = Cast<UMeshComponent>(Child);
			if (Mesh && Child->GetAttachSocketName() == PreviewAttachSocket &&
				Mesh->DoesSocketExist(TraceData->BaseSocket) && Mesh->DoesSocketExist(TraceData->TipSocket))
			{
				PreviewWeapon = Mesh;
				break;
			}
		}
		Component->SetWeaponMesh(PreviewWeapon);
		Component->DebugSettings = DebugSettings;
	}
#endif
	if (Component)
	{
		Component->StartTrace(Request);
	}
}

void UTerAnimNotifyState_PlayerAttack::NotifyTick(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	if (UTerPlayerAttackComponent* Component = FindTraceComponent(MeshComp))
	{
		Component->UpdateTrace(this, EventReference);
	}
}

void UTerAnimNotifyState_PlayerAttack::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (UTerPlayerAttackComponent* Component = FindTraceComponent(MeshComp))
	{
		Component->EndTrace(this, &EventReference);
	}
}

void UTerAnimNotifyState_PlayerAttack::BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyBegin(Payload.SkelMeshComponent, Payload.SequenceAsset,
		Payload.NotifyEvent ? Payload.NotifyEvent->GetDuration() : 0.0f, Reference);
}

void UTerAnimNotifyState_PlayerAttack::BranchingPointNotifyTick(FBranchingPointNotifyPayload& Payload, float FrameDeltaTime)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	NotifyTick(Payload.SkelMeshComponent, Payload.SequenceAsset, FrameDeltaTime, Reference);
}

void UTerAnimNotifyState_PlayerAttack::BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload)
{
	FAnimNotifyEventReference Reference(Payload.NotifyEvent, Payload.SequenceAsset);
	Reference.AddContextData<UE::Anim::FAnimNotifyMontageInstanceContext>(Payload.MontageInstanceID);
	Reference.AddContextData<UE::Anim::FAnimNotifyEndDataContext>(Payload.bReachedEnd);
	NotifyEnd(Payload.SkelMeshComponent, Payload.SequenceAsset, Reference);
}
