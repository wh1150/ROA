#include "TerComboComponent.h"

UTerComboComponent::UTerComboComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

ETerAttackType UTerComboComponent::ResolveAttack(ETerAttackInput Input) const
{
	const bool bWeak = Input == ETerAttackInput::Weak;
	if (AttackHistory.IsEmpty())
	{
		return bWeak ? ETerAttackType::Weak01 : ETerAttackType::Strong01;
	}
	if (AttackHistory.Num() == 1)
	{
		return bWeak ? ETerAttackType::Weak02 : ETerAttackType::Strong02;
	}
	if (AttackHistory[0] == ETerAttackType::Weak01)
	{
		if (AttackHistory[1] == ETerAttackType::Weak02)
		{
			return bWeak ? ETerAttackType::Burst_WWW : ETerAttackType::Burst_WWS;
		}
		return bWeak ? ETerAttackType::Burst_WSW : ETerAttackType::Burst_WSS;
	}
	if (AttackHistory[1] == ETerAttackType::Weak02)
	{
		return bWeak ? ETerAttackType::Burst_SWW : ETerAttackType::Burst_SWS;
	}
	return bWeak ? ETerAttackType::Burst_SSW : ETerAttackType::Burst_SSS;
}

bool UTerComboComponent::IsInputBufferOpen() const
{
	return bAttacking && !bDiscardAttackResult &&
		(ComboState == ETerComboState::InputBuffer || ComboState == ETerComboState::ComboTransition);
}

void UTerComboComponent::BeginAttack(ETerAttackType AttackType)
{
	CurrentAttack = AttackType;
	bAttacking = true;
	ComboState = ETerComboState::Attacking;
	bDiscardAttackResult = false;
	PendingAbility = FGameplayAbilitySpecHandle();
}

FGameplayAbilitySpecHandle UTerComboComponent::FinishAttack(bool bWasCancelled)
{
	if (!bAttacking)
	{
		return FGameplayAbilitySpecHandle();
	}
	bAttacking = false;
	if (bWasCancelled || bDiscardAttackResult || ComboState != ETerComboState::ComboTransition ||
		!PendingAbility.IsValid())
	{
		ResetCombo();
		return FGameplayAbilitySpecHandle();
	}

	const FGameplayAbilitySpecHandle NextAbility = PendingAbility;
	PendingAbility = FGameplayAbilitySpecHandle();
	AttackHistory.Add(CurrentAttack);
	if (AttackHistory.Num() == 3)
	{
		ResetCombo();
	}
	return NextAbility;
}

void UTerComboComponent::QueueAttack(FGameplayAbilitySpecHandle AbilityHandle)
{
	if (IsInputBufferOpen())
	{
		PendingAbility = AbilityHandle;
		if (ComboState == ETerComboState::ComboTransition)
		{
			OnTransitionReady.Broadcast();
		}
	}
}

void UTerComboComponent::OpenInputBuffer()
{
	if (bAttacking && !bDiscardAttackResult && ComboState == ETerComboState::Attacking)
	{
		ComboState = ETerComboState::InputBuffer;
	}
}

void UTerComboComponent::OpenTransition()
{
	if (bAttacking && !bDiscardAttackResult &&
		(ComboState == ETerComboState::Attacking || ComboState == ETerComboState::InputBuffer))
	{
		ComboState = ETerComboState::ComboTransition;
		if (PendingAbility.IsValid())
		{
			OnTransitionReady.Broadcast();
		}
	}
}

void UTerComboComponent::EnterCanMove()
{
	ResetCombo();
	OnCanMove.Broadcast();
}

void UTerComboComponent::ResetCombo()
{
	AttackHistory.Reset();
	PendingAbility = FGameplayAbilitySpecHandle();
	ComboState = ETerComboState::CanMove;
	bDiscardAttackResult = bAttacking;
}

void UTerComboComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetCombo();
	Super::EndPlay(EndPlayReason);
}
