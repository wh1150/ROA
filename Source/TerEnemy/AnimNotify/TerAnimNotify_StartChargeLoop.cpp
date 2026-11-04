#include "TerAnimNotify_StartChargeLoop.h"
#include "Character/TeMeleerWalkerCharacter.h"
#include "Ability/TerGA_EnemyCharge.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Components/SkeletalMeshComponent.h"

void UTerAnimNotify_StartChargeLoop::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	const ATeMeleerWalkerCharacter* Enemy = MeshComp ? Cast<ATeMeleerWalkerCharacter>(MeshComp->GetOwner()) : nullptr;
	if (!IsValid(Enemy) || !IsValid(Enemy->AbilitySystemComponent)) return;

	const FGameplayAbilitySpec* Spec = Enemy->AbilitySystemComponent->FindAbilitySpecFromClass(UTerGA_EnemyCharge::StaticClass());
	UTerGA_EnemyCharge* ChargeGA = Spec ? Cast<UTerGA_EnemyCharge>(Spec->GetPrimaryInstance()) : nullptr;

	if (ChargeGA && ChargeGA->IsActive()) ChargeGA->StartChargeLoop();
}