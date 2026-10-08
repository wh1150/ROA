#include "Boss/Ability/GE/BossDamageEffect.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"

UBossDamageEffect::UBossDamageEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	DamageSetByCallerTag = TerCombatGameplayTags::Data_Damage_Fixed;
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
		|| (bCanBeGuarded && TargetASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_PerfectGuard))) { return false; }
	FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
	Context.AddHitResult(Hit);
	const FGameplayEffectSpecHandle Spec = SourceASC->MakeOutgoingSpec(DamageEffect, 1.0f, Context);
	if (!Spec.IsValid()) { return false; }
	Spec.Data->SetSetByCallerMagnitude(Effect->DamageSetByCallerTag, Damage);
	SourceASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);
	return true;
}
