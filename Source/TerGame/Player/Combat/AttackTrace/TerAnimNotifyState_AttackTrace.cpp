#include "TerAnimNotifyState_AttackTrace.h"

#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/TerPlayerAttackMessage.h"
#include "Player/TerPlayerTags.h"
#include "TerAttackTraceComponent.h"
#include "TerAttackTraceData.h"

UTerAnimNotifyState_AttackTrace::UTerAnimNotifyState_AttackTrace()
{
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = true;
#endif
}

UTerAttackTraceComponent* UTerAnimNotifyState_AttackTrace::FindTraceComponent(USkeletalMeshComponent* MeshComp) const
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	return Owner ? Owner->FindComponentByClass<UTerAttackTraceComponent>() : nullptr;
}

void UTerAnimNotifyState_AttackTrace::NotifyBegin(USkeletalMeshComponent* MeshComp,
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
	UTerAttackTraceComponent* Component = FindTraceComponent(MeshComp);
	if (UWorld* World = MeshComp->GetWorld(); World && World->IsGameWorld() &&
		UGameplayMessageSubsystem::HasInstance(Owner))
	{
		FTerPlayerAttackTimingMessage Message;
		Message.Character = Owner;
		UGameplayMessageSubsystem::Get(Owner).BroadcastMessage(TerPlayerTags::Message_Player_AttackTiming, Message);
	}

	FTerAttackTraceRequest Request;
	Request.TraceData = TraceData;
	Request.Source = this;
	Request.BaseOffset = BaseOffset;
	Request.TipOffset = TipOffset;
	Request.DamageMultiplier = DamageMultiplier;
	Request.PoiseMultiplier = PoiseMultiplier;
	Request.ReactionStageOverride = ReactionStageOverride;
	Request.AttackSourceOverride = AttackSourceOverride;
	if (!TraceData)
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
			Component = NewObject<UTerAttackTraceComponent>(MeshComp->GetOwner(), NAME_None, RF_Transient);
			Component->RegisterComponent();
		}
		if (Component->IsTracing())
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

void UTerAnimNotifyState_AttackTrace::NotifyTick(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	if (UTerAttackTraceComponent* Component = FindTraceComponent(MeshComp))
	{
		Component->UpdateTrace(this);
	}
}

void UTerAnimNotifyState_AttackTrace::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (UTerAttackTraceComponent* Component = FindTraceComponent(MeshComp))
	{
		Component->EndTrace(this);
	}
}
