#include "TerAnimNotifyState_AttackRotation.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Player/Component/TerCharacterMovementComponent.h"

UTerAnimNotifyState_AttackRotation::UTerAnimNotifyState_AttackRotation()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotifyState_AttackRotation::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerCharacterMovementComponent* Movement = Owner ? Owner->FindComponentByClass<UTerCharacterMovementComponent>() : nullptr)
	{
		Movement->BeginAttackRotationWindow();
	}
}

void UTerAnimNotifyState_AttackRotation::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerCharacterMovementComponent* Movement = Owner ? Owner->FindComponentByClass<UTerCharacterMovementComponent>() : nullptr)
	{
		Movement->EndAttackRotationWindow();
	}
}
