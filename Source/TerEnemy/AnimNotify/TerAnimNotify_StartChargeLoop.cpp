#include "TerAnimNotify_StartChargeLoop.h"
#include "Character/TerMeleeWalkerCharacter.h"
#include "Ability/TerGA_SpearWalkerCharge.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"

void UTerAnimNotify_StartChargeLoop::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	const ATerMeleeWalkerCharacter* Enemy = MeshComp ? Cast<ATerMeleeWalkerCharacter>(MeshComp->GetOwner()) : nullptr;
	if (!IsValid(Enemy) || !IsValid(Enemy->AbilitySystemComponent)) return;

	const FGameplayAbilitySpec* Spec = Enemy->AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_SpearWalkerCharge::StaticClass());
	UTerGA_SpearWalkerCharge* ChargeGA = Spec ? Cast<UTerGA_SpearWalkerCharge>(Spec->GetPrimaryInstance()) : nullptr;

	if (ChargeGA && ChargeGA->IsActive()) ChargeGA->StartChargeLoop();
}