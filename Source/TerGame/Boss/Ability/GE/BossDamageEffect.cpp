#include "Boss/Ability/GE/BossDamageEffect.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"

UE_DEFINE_GAMEPLAY_TAG(TAG_Ter_Combat_Data_Damage, "Ter.Combat.Data.Damage");
UE_DEFINE_GAMEPLAY_TAG(TAG_Ter_Combat_State_PerfectGuard, "Ter.Combat.State.PerfectGuard");

UBossDamageEffect::UBossDamageEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	DamageSetByCallerTag = TAG_Ter_Combat_Data_Damage;
}

bool UBossDamageLibrary::ApplyDamage(UAbilitySystemComponent* SourceASC, AActor* Target, const FHitResult& Hit,
	float Damage, bool bCanBeGuarded, TSubclassOf<UGameplayEffect> DamageEffect)
{
	if (!IsValid(SourceASC) || !SourceASC->GetOwner() || !SourceASC->GetOwner()->HasAuthority()
		|| !IsValid(Target) || !FMath::IsFinite(Damage) || Damage <= 0.0f || !DamageEffect) { return false; }
	const UBossDamageEffect* Effect = Cast<UBossDamageEffect>(DamageEffect.GetDefaultObject());
	if (!Effect || !Effect->DamageSetByCallerTag.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[BossDamage] DamageEffect requires a BossDamageEffect parent and a valid Damage SetByCaller Tag."));
		return false;
	}
	UAbilitySystemComponent* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	if (!TargetASC
		|| (bCanBeGuarded && TargetASC->HasMatchingGameplayTag(TAG_Ter_Combat_State_PerfectGuard))) { return false; }
	FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
	Context.AddHitResult(Hit);
	const FGameplayEffectSpecHandle Spec = SourceASC->MakeOutgoingSpec(DamageEffect, 1.0f, Context);
	if (!Spec.IsValid()) { return false; }
	Spec.Data->SetSetByCallerMagnitude(Effect->DamageSetByCallerTag, Damage);
	SourceASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);
	return true;
}
