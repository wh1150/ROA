#include "TerComboComponent.h"

#include "Items/TerItemTags.h"

UTerComboComponent::UTerComboComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FGameplayTag UTerComboComponent::ResolveAttack(const ETerAttackInput Input) const
{
	const bool bWeak = Input == ETerAttackInput::Weak;
	if (AttackHistory.IsEmpty())
	{
		return bWeak ? TerItemTags::Equipment_Katana_Attack1 : TerItemTags::Equipment_GreatSword_Attack1;
	}
	if (AttackHistory.Num() == 1)
	{
		return bWeak ? TerItemTags::Equipment_Katana_Attack2 : TerItemTags::Equipment_GreatSword_Attack2;
	}
	const bool bFirstWeak = AttackHistory[0] == ETerAttackInput::Weak;
	const bool bSecondWeak = AttackHistory[1] == ETerAttackInput::Weak;
	if (bFirstWeak)
	{
		if (bSecondWeak)
		{
			return bWeak ? TerItemTags::Equipment_Katana_WWW : TerItemTags::Equipment_GreatSword_WWS;
		}
		return bWeak ? TerItemTags::Equipment_Katana_WSW : TerItemTags::Equipment_GreatSword_WSS;
	}
	if (bSecondWeak)
	{
		return bWeak ? TerItemTags::Equipment_Katana_SWW : TerItemTags::Equipment_GreatSword_SWS;
	}
	return bWeak ? TerItemTags::Equipment_Katana_SSW : TerItemTags::Equipment_GreatSword_SSS;
}

bool UTerComboComponent::IsInputBufferOpen() const
{
	return bAttacking && !bDiscardAttackResult &&
		(ComboState == ETerComboState::InputBuffer || ComboState == ETerComboState::ComboTransition);
}

void UTerComboComponent::BeginAttack(const ETerAttackInput AttackInput)
{
	CurrentAttackInput = AttackInput;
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
	AttackHistory.Add(CurrentAttackInput);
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
