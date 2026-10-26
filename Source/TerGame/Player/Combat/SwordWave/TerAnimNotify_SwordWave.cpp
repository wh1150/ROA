#include "TerAnimNotify_SwordWave.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/SkeletalMeshComponent.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Attack.h"
#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"

UTerAnimNotify_SwordWave::UTerAnimNotify_SwordWave()
{
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = false;
#endif
}

void UTerAnimNotify_SwordWave::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	const UAbilitySystemComponent* ASC = Owner
		? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Owner) : nullptr;
	const auto* Attack = ASC ? Cast<UTerGameplayAbility_Attack>(ASC->GetAnimatingAbility()) : nullptr;
	if (Attack && Attack->IsActive() && Attack->GetActiveBurstSlotUpgradeModule())
	{
		FGameplayEventData Event = Attack->MakeAttackEventData();
		// Shared notify data is read synchronously by the equipped module's passive ability.
		Event.OptionalObject = this;
		Event.OptionalObject2 = Attack->GetActiveBurstSlotUpgradeModule();
		UTerPlayerEventLibrary::SendPlayerGameplayEvent(Owner, TerPlayerEventTags::Attack_SwordWave, Event);
	}
}

FString UTerAnimNotify_SwordWave::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Sword Wave: %s / %s"), bThrust ? TEXT("Thrust") : TEXT("Slash"),
		*UEnum::GetValueAsString(Strength));
}
