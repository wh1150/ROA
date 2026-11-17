#include "Boss/Stalker/TerStalkerMachineGunAbility.h"

#include "AbilitySystemComponent.h"
#include "Boss/TerBossGunComponent.h"
#include "Boss/TerBossPatternData.h"
#include "GameFramework/Actor.h"

void UStalkerMachineGunAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	MovementDirection = FVector(0.0f, FMath::RandBool() ? 1.0f : -1.0f, 0.0f);
	const AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const FGameplayAbilitySpec* Spec = ActorInfo && ActorInfo->AbilitySystemComponent.IsValid()
		? ActorInfo->AbilitySystemComponent->FindAbilitySpecFromHandle(Handle) : nullptr;
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	if (UBossGunComponent* Gun = Avatar ? Avatar->FindComponentByClass<UBossGunComponent>() : nullptr)
	{
		if (Pattern) { Gun->SetDamageOverride(Pattern->Damage, Pattern->PoiseDamage); }
		Gun->SetSweepMirror(bRandomSweepSide && FMath::RandBool());
		Gun->SetStitchTurnSpeed(StitchTurnSpeed);
	}
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UStalkerMachineGunAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	const AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	if (UBossGunComponent* Gun = Avatar ? Avatar->FindComponentByClass<UBossGunComponent>() : nullptr)
	{
		Gun->StopFiring();
		Gun->SetDamageOverride(-1.0f, -1.0f);
		Gun->SetSweepMirror(false);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
