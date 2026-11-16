#include "TerAnimNotifyState_PlayerAttackRotation.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Player/Component/TerCharacterMovementComponent.h"

UTerAnimNotifyState_PlayerAttackRotation::UTerAnimNotifyState_PlayerAttackRotation()
{
	bIsNativeBranchingPoint = true;
}

void UTerAnimNotifyState_PlayerAttackRotation::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerCharacterMovementComponent* Movement = Owner ? Owner->FindComponentByClass<UTerCharacterMovementComponent>() : nullptr)
	{
		Movement->BeginAttackRotationWindow();
	}
}

void UTerAnimNotifyState_PlayerAttackRotation::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UTerCharacterMovementComponent* Movement = Owner ? Owner->FindComponentByClass<UTerCharacterMovementComponent>() : nullptr)
	{
		Movement->EndAttackRotationWindow();
	}
}
