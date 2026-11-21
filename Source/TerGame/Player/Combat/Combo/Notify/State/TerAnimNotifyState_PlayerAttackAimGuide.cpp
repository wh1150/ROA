#include "TerAnimNotifyState_PlayerAttackAimGuide.h"

#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Player/Component/TerCharacterMovementComponent.h"

UTerAnimNotifyState_PlayerAttackAimGuide::UTerAnimNotifyState_PlayerAttackAimGuide()
{
	bIsNativeBranchingPoint = true;
}

const UTerAnimNotifyState_PlayerAttackAimGuide* UTerAnimNotifyState_PlayerAttackAimGuide::FindInMontage(const UAnimMontage* Montage)
{
	if (Montage)
	{
		for (const FAnimNotifyEvent& Event : Montage->Notifies)
		{
			if (const ThisClass* Guide = Cast<ThisClass>(Event.NotifyStateClass))
			{
				return Guide;
			}
		}
	}
	return nullptr;
}

void UTerAnimNotifyState_PlayerAttackAimGuide::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerCharacterMovementComponent* Movement = Owner ? Owner->FindComponentByClass<UTerCharacterMovementComponent>() : nullptr)
	{
		Movement->BeginAttackAimGuide(TurnSpeed, EndGuideDistance, EndGuideAngle);
	}
}

void UTerAnimNotifyState_PlayerAttackAimGuide::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerCharacterMovementComponent* Movement = Owner ? Owner->FindComponentByClass<UTerCharacterMovementComponent>() : nullptr)
	{
		Movement->EndAttackAimGuide();
	}
}
