#include "Player/Component/TerDroneKickRecoveryComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"

UTerDroneKickRecoveryComponent::UTerDroneKickRecoveryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerDroneKickRecoveryComponent::Start(ACharacter* Character, UAnimMontage* Montage)
{
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim || !Montage || !Anim->Montage_IsPlaying(Montage)
		|| !Montage->IsValidSectionName(TEXT("RecoveryAir")) || !Montage->IsValidSectionName(TEXT("Land"))) return;
	auto* Movement = Cast<UTerCharacterMovementComponent>(Character->GetCharacterMovement());
	if (!Movement) return;
	if (auto* Previous = Character->FindComponentByClass<UTerDroneKickRecoveryComponent>()) Previous->Finish();

	auto* Recovery = NewObject<UTerDroneKickRecoveryComponent>(Character);
	Recovery->RegisterComponent();
	Recovery->Animation = Anim;
	Recovery->RecoveryMontage = Montage;
	Recovery->bPreviousControllerYaw = Character->bUseControllerRotationYaw;
	Recovery->bRotationLocked = true;
	Movement->SetDroneKickRecoveryActive(true);
	Character->bUseControllerRotationYaw = false;
	Character->LandedDelegate.AddUniqueDynamic(Recovery, &ThisClass::HandleLanded);
	Anim->OnMontageEnded.AddUniqueDynamic(Recovery, &ThisClass::HandleMontageEnded);
}

void UTerDroneKickRecoveryComponent::HandleLanded(const FHitResult& Hit)
{
	if (UAnimInstance* Anim = Animation.Get(); Anim && Anim->Montage_IsPlaying(RecoveryMontage.Get()))
	{
		// A very short drop can land before the follow-through finishes. Keep that rotation continuous.
		if (Anim->Montage_GetCurrentSection(RecoveryMontage.Get()) == TEXT("Kick"))
		{
			Anim->Montage_SetNextSection(TEXT("Kick"), TEXT("Land"), RecoveryMontage.Get());
		}
		else
		{
			Anim->Montage_JumpToSection(TEXT("Land"), RecoveryMontage.Get());
		}
	}
	else
	{
		Finish();
	}
}

void UTerDroneKickRecoveryComponent::HandleMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage == RecoveryMontage.Get()) Finish();
}

void UTerDroneKickRecoveryComponent::Cleanup()
{
	if (UAnimInstance* Anim = Animation.Get()) Anim->OnMontageEnded.RemoveDynamic(this, &ThisClass::HandleMontageEnded);
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		Character->LandedDelegate.RemoveDynamic(this, &ThisClass::HandleLanded);
		if (bRotationLocked)
		{
			if (auto* Movement = Cast<UTerCharacterMovementComponent>(Character->GetCharacterMovement()))
			{
				Movement->SetDroneKickRecoveryActive(false);
			}
			Character->bUseControllerRotationYaw = bPreviousControllerYaw;
		}
	}
	bRotationLocked = false;
}

void UTerDroneKickRecoveryComponent::Finish()
{
	Cleanup();
	DestroyComponent();
}

void UTerDroneKickRecoveryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Cleanup();
	Super::EndPlay(EndPlayReason);
}
