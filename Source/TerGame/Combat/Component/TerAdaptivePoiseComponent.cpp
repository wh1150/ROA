#include "Combat/Component/TerAdaptivePoiseComponent.h"

#include "AbilitySystemComponent.h"
#include "Combat/GAS/TerGE_AdaptivePoiseBonus.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"

UTerAdaptivePoiseComponent::UTerAdaptivePoiseComponent()
{
	ReactionImmunityDuration = 0.0f;
}

int32 UTerAdaptivePoiseComponent::GetAdaptivePoiseStackCount() const
{
	return AdaptivePoiseStackCount;
}

void UTerAdaptivePoiseComponent::OnPoiseBroken(UAbilitySystemComponent* AbilitySystem)
{
	Super::OnPoiseBroken(AbilitySystem);

	const AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!AbilitySystem || !Owner || !Owner->HasAuthority() || !World)
	{
		return;
	}

	++AdaptivePoiseStackCount;
	const float IncreasePerStack = FMath::IsFinite(PoiseIncreasePerStack)
		? FMath::Max(0.0f, PoiseIncreasePerStack)
		: 10.0f;
	const float BonusMagnitude = IncreasePerStack * AdaptivePoiseStackCount;
	const uint32 GenerationBeforeUpdate = ResetGeneration;
	BonusAbilitySystem = AbilitySystem;

	if (AbilitySystem->GetActiveGameplayEffect(BonusEffectHandle))
	{
		AbilitySystem->UpdateActiveGameplayEffectSetByCallerMagnitude(
			BonusEffectHandle,
			TerCombatGameplayTags::Data_AdaptivePoiseBonus,
			BonusMagnitude);
	}
	else
	{
		FGameplayEffectSpecHandle Spec = AbilitySystem->MakeOutgoingSpec(
			UTerGE_AdaptivePoiseBonus::StaticClass(), 1.0f, AbilitySystem->MakeEffectContext());
		if (Spec.IsValid())
		{
			Spec.Data->SetSetByCallerMagnitude(TerCombatGameplayTags::Data_AdaptivePoiseBonus, BonusMagnitude);
			const FActiveGameplayEffectHandle AppliedHandle = AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());

			// Attribute callbacks can uninitialize this component before application returns its handle.
			if (ResetGeneration != GenerationBeforeUpdate)
			{
				AbilitySystem->RemoveActiveGameplayEffect(AppliedHandle);
				return;
			}

			BonusEffectHandle = AppliedHandle;
		}
	}

	if (ResetGeneration != GenerationBeforeUpdate)
	{
		return;
	}

	const float ResetDelay = FMath::IsFinite(StackResetDelay)
		? FMath::Max(0.01f, StackResetDelay)
		: 2.0f;
	World->GetTimerManager().SetTimer(
		StackResetTimerHandle,
		this,
		&ThisClass::ResetAdaptivePoise,
		ResetDelay,
		false);
}

void UTerAdaptivePoiseComponent::OnAbilitySystemUninitializing(UAbilitySystemComponent* AbilitySystem)
{
	ResetAdaptivePoise();
	Super::OnAbilitySystemUninitializing(AbilitySystem);
}

void UTerAdaptivePoiseComponent::ResetAdaptivePoise()
{
	++ResetGeneration;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StackResetTimerHandle);
	}

	UAbilitySystemComponent* AbilitySystem = BonusAbilitySystem.Get();
	const FActiveGameplayEffectHandle EffectToRemove = BonusEffectHandle;
	BonusEffectHandle.Invalidate();
	BonusAbilitySystem.Reset();
	AdaptivePoiseStackCount = 0;

	// Clear local ownership first because removing the GE can synchronously notify attribute listeners.
	if (AbilitySystem && EffectToRemove.IsValid())
	{
		AbilitySystem->RemoveActiveGameplayEffect(EffectToRemove);
	}
}
