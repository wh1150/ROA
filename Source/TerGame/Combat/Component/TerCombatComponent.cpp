#include "Combat/Component/TerCombatComponent.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

UTerCombatComponent::UTerCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerCombatComponent::InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent)
{
	if (AbilitySystemComponent.Get() == InAbilitySystemComponent)
	{
		return;
	}

	UninitializeFromAbilitySystem();
	AbilitySystemComponent = InAbilitySystemComponent;
	PoiseComponent = GetOwner() ? GetOwner()->FindComponentByClass<UTerPoiseComponent>() : nullptr;
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		ClearOwnedStateTags();
	}
	bRegenerativeArmorBroken = false;
}

void UTerCombatComponent::UninitializeFromAbilitySystem()
{
	ClearArmorRecoveryTimers();
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		if (GetOwner() && GetOwner()->HasAuthority() && AbilitySystem->GetAvatarActor() == GetOwner())
		{
			ClearOwnedStateTags();
		}
	}

	AbilitySystemComponent.Reset();
	PoiseComponent.Reset();
	ActiveReaction = ETerCombatReaction::None;
	bDead = false;
	bRegenerativeArmorBroken = false;
}

void UTerCombatComponent::HandleDamageResolved(
	const FTerCombatHitData& CombatHitData,
	const FTerDamageResolution& Resolution)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || !GetOwner() || !GetOwner()->HasAuthority() || bDead)
	{
		return;
	}

	if (Resolution.RegenerativeArmorDamage > 0.0f)
	{
		const float Armor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
		if (Armor <= 0.0f)
		{
			if (!bRegenerativeArmorBroken)
			{
				bRegenerativeArmorBroken = true;
				ClearArmorRecoveryTimers();
				if (BrokenArmorRecoveryDelay <= 0.0f)
				{
					RecoverBrokenArmor();
				}
				else if (UWorld* World = GetWorld())
				{
					World->GetTimerManager().SetTimer(
						BrokenArmorRecoveryTimerHandle,
						this,
						&ThisClass::RecoverBrokenArmor,
						BrokenArmorRecoveryDelay,
						false);
				}
			}
		}
		else if (!bRegenerativeArmorBroken)
		{
			ScheduleArmorRecovery();
		}
	}

	if (Resolution.bKilled)
	{
		EnterDeath(CombatHitData.GetAttackDirection());
		return;
	}
	if (Resolution.DefenseResult == ETerDamageDefenseResult::GuardBroken)
	{
		BeginReaction(ETerCombatReaction::GuardBroken, CombatHitData.GetAttackDirection());
	}
	else if (Resolution.bArmorDepleted)
	{
		BeginReaction(ETerCombatReaction::ArmorDepleted, CombatHitData.GetAttackDirection());
	}
	else if (Resolution.bPoiseBroken)
	{
		BeginReaction(ETerCombatReaction::PoiseBroken, CombatHitData.GetAttackDirection());
	}
}

void UTerCombatComponent::FinishReaction()
{
	if (bDead || ActiveReaction == ETerCombatReaction::None)
	{
		return;
	}

	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
	}
	ActiveReaction = ETerCombatReaction::None;
}

void UTerCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UninitializeFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

void UTerCombatComponent::BeginReaction(const ETerCombatReaction Reaction, const FVector& AttackDirection)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead || Reaction == ETerCombatReaction::None || Reaction == ETerCombatReaction::Death)
	{
		return;
	}

	const bool bRepeatGuardBreak = Reaction == ETerCombatReaction::GuardBroken
		&& ActiveReaction == ETerCombatReaction::GuardBroken;
	if (ActiveReaction != ETerCombatReaction::None && !bRepeatGuardBreak)
	{
		return;
	}

	ActiveReaction = Reaction;
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 1);
	if (IsStaggered())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 1);
	}
	AbilitySystem->CancelAbilities();
	if (UTerPoiseComponent* Poise = PoiseComponent.Get())
	{
		Poise->ClearAttackHyperArmor();
	}
	OnReactionRequested.Broadcast(Reaction, AttackDirection);
}

void UTerCombatComponent::EnterDeath(const FVector& AttackDirection)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead)
	{
		return;
	}

	bDead = true;
	ActiveReaction = ETerCombatReaction::Death;
	ClearArmorRecoveryTimers();
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 1);
	AbilitySystem->CancelAbilities();
	if (UTerPoiseComponent* Poise = PoiseComponent.Get())
	{
		Poise->ClearAttackHyperArmor();
	}
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		Character->GetCharacterMovement()->DisableMovement();
	}
	OnReactionRequested.Broadcast(ETerCombatReaction::Death, AttackDirection);
}

void UTerCombatComponent::ScheduleArmorRecovery()
{
	if (ArmorRecoveryDelay <= 0.0f)
	{
		BeginArmorRecovery();
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ArmorRecoveryTickTimerHandle);
		World->GetTimerManager().SetTimer(
			ArmorRecoveryDelayTimerHandle,
			this,
			&ThisClass::BeginArmorRecovery,
			ArmorRecoveryDelay,
			false);
	}
}

void UTerCombatComponent::BeginArmorRecovery()
{
	if (bDead || bRegenerativeArmorBroken)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		const float Interval = FMath::Max(0.01f, ArmorRecoveryTickInterval);
		World->GetTimerManager().SetTimer(
			ArmorRecoveryTickTimerHandle,
			this,
			&ThisClass::RecoverArmorTick,
			Interval,
			true);
	}
}

void UTerCombatComponent::RecoverArmorTick()
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead || bRegenerativeArmorBroken)
	{
		ClearArmorRecoveryTimers();
		return;
	}

	const float MaxArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	const float CurrentArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const float RecoveredArmor = FMath::Min(
		MaxArmor,
		CurrentArmor + MaxArmor * FMath::Max(0.0f, ArmorRecoveryRatePerSecond) * FMath::Max(0.01f, ArmorRecoveryTickInterval));
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), RecoveredArmor);
	if (RecoveredArmor >= MaxArmor)
	{
		ClearArmorRecoveryTimers();
	}
}

void UTerCombatComponent::RecoverBrokenArmor()
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead)
	{
		return;
	}

	const float MaxArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	const float CurrentArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	AbilitySystem->SetNumericAttributeBase(
		UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(),
		FMath::Max(CurrentArmor, MaxArmor * FMath::Clamp(BrokenArmorRecoveryRatio, 0.0f, 1.0f)));
	bRegenerativeArmorBroken = false;
	BeginArmorRecovery();
}

void UTerCombatComponent::ClearArmorRecoveryTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ArmorRecoveryDelayTimerHandle);
		World->GetTimerManager().ClearTimer(ArmorRecoveryTickTimerHandle);
		World->GetTimerManager().ClearTimer(BrokenArmorRecoveryTimerHandle);
	}
}

void UTerCombatComponent::ClearOwnedStateTags()
{
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 0);
	}
}
