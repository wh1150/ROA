#include "TerComboComponent.h"
#include "TerChargeComboComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Items/TerItemTags.h"
#include "Player/TerPlayerActionStateMessage.h"
#include "Player/TerPlayerTags.h"

#if !UE_BUILD_SHIPPING
#include "Player/Component/TerPlayerDebugComponent.h"
#endif

UTerComboComponent::UTerComboComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UTerComboComponent* UTerComboComponent::FindActiveCombo(const AActor* Actor)
{
	if (!Actor)
	{
		return nullptr;
	}
	if (UTerChargeComboComponent* ChargeCombo = Actor->FindComponentByClass<UTerChargeComboComponent>())
	{
		return ChargeCombo;
	}
	return Actor->FindComponentByClass<UTerComboComponent>();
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
	return IsAttacking() && ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_PreInput);
}

bool UTerComboComponent::IsAttacking() const
{
	return ActionState == TerPlayerTags::State_Action_Attack;
}

bool UTerComboComponent::CanDash() const
{
	return !IsAttacking() || ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_CanDash) ||
		ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_Transition);
}

ETerComboState UTerComboComponent::GetComboState() const
{
	if (!IsAttacking() || ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_CanMove))
	{
		return ETerComboState::CanMove;
	}
	if (ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_Transition))
	{
		return ETerComboState::ComboTransition;
	}
	return IsInputBufferOpen() ? ETerComboState::InputBuffer : ETerComboState::Attacking;
}

void UTerComboComponent::BeginAttack(const ETerAttackInput AttackInput)
{
	ActiveDashWindows.Reset();
	bDashAllowedUntilAttackEnd = false;
	CurrentAttackInput = AttackInput;
	PendingAbility = FGameplayAbilitySpecHandle();
	SetActionState(TerPlayerTags::State_Action_Attack, FGameplayTagContainer());
}

FGameplayAbilitySpecHandle UTerComboComponent::FinishAttack(bool bWasCancelled)
{
	if (!IsAttacking())
	{
		return FGameplayAbilitySpecHandle();
	}
	if (bWasCancelled || !ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_Transition) || !PendingAbility.IsValid())
	{
		ResetCombo();
		return FGameplayAbilitySpecHandle();
	}

	const FGameplayAbilitySpecHandle NextAbility = PendingAbility;
	PendingAbility = FGameplayAbilitySpecHandle();
	// CanMove already reset the combo, so an attack from it starts a new one.
	if (!ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_CanMove))
	{
		AttackHistory.Add(CurrentAttackInput);
	}
	if (AttackHistory.Num() == 3)
	{
		ResetCombo();
	}
	else
	{
		ActiveDashWindows.Reset();
		bDashAllowedUntilAttackEnd = false;
		SetActionState(FGameplayTag(), FGameplayTagContainer());
	}
	return NextAbility;
}

void UTerComboComponent::QueueAttack(FGameplayAbilitySpecHandle AbilityHandle)
{
	if (IsInputBufferOpen())
	{
		PendingAbility = AbilityHandle;
		if (ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_Transition))
		{
			OnTransitionReady.Broadcast();
		}
	}
}

void UTerComboComponent::OpenInputBuffer()
{
	if (IsAttacking() && !ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_PreInput))
	{
		FGameplayTagContainer Windows = ActionWindows;
		Windows.AddTag(TerPlayerTags::Phase_Attack_PreInput);
		SetActionState(ActionState, Windows);
	}
}

void UTerComboComponent::OpenTransition()
{
	if (IsAttacking() && !ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_Transition))
	{
		FGameplayTagContainer Windows = ActionWindows;
		Windows.AddTag(TerPlayerTags::Phase_Attack_PreInput);
		Windows.AddTag(TerPlayerTags::Phase_Attack_Transition);
		SetActionState(ActionState, Windows);
		if (IsAttacking() && PendingAbility.IsValid())
		{
			OnTransitionReady.Broadcast();
		}
	}
}

void UTerComboComponent::EnterCanMove()
{
	if (!IsAttacking() || ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_CanMove))
	{
		return;
	}
	if (PendingAbility.IsValid())
	{
		OpenTransition();
		return;
	}
	AttackHistory.Reset();
	FGameplayTagContainer Windows = ActionWindows;
	Windows.AddTag(TerPlayerTags::Phase_Attack_PreInput);
	Windows.AddTag(TerPlayerTags::Phase_Attack_Transition);
	Windows.AddTag(TerPlayerTags::Phase_Attack_CanMove);
	SetActionState(ActionState, Windows);
	if (IsAttacking() && ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_CanMove))
	{
		OnCanMove.Broadcast();
	}
}

bool UTerComboComponent::RequestMovement()
{
	if (IsAttacking() && !ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_CanMove))
	{
		return false;
	}
	if (IsAttacking())
	{
#if !UE_BUILD_SHIPPING
		if (UTerPlayerDebugComponent* Debug = GetOwner() ? GetOwner()->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr)
		{
			Debug->RecordEvent(TEXT("Attack cancel requested: movement"));
		}
#endif
		OnMovementRequested.Broadcast();
	}
	return !IsAttacking();
}

void UTerComboComponent::OpenDash()
{
	if (IsAttacking())
	{
		bDashAllowedUntilAttackEnd = true;
		UpdateDashWindow();
	}
}

void UTerComboComponent::BeginDashWindow(const UTerAnimNotifyState_CanDash* Source)
{
	if (IsAttacking() && Source)
	{
		ActiveDashWindows.Add(Source);
		UpdateDashWindow();
	}
}

void UTerComboComponent::EndDashWindow(const UTerAnimNotifyState_CanDash* Source)
{
	if (ActiveDashWindows.Remove(Source) > 0)
	{
		UpdateDashWindow();
	}
}

void UTerComboComponent::UpdateDashWindow()
{
	const bool bCanDash = bDashAllowedUntilAttackEnd || !ActiveDashWindows.IsEmpty();
	if (!IsAttacking() || ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_CanDash) == bCanDash)
	{
		return;
	}
	FGameplayTagContainer Windows = ActionWindows;
	if (bCanDash)
	{
		Windows.AddTag(TerPlayerTags::Phase_Attack_CanDash);
	}
	else
	{
		Windows.RemoveTag(TerPlayerTags::Phase_Attack_CanDash);
	}
	SetActionState(ActionState, Windows);
}

bool UTerComboComponent::RequestDash()
{
	if (!CanDash())
	{
		return false;
	}
	if (IsAttacking())
	{
#if !UE_BUILD_SHIPPING
		if (UTerPlayerDebugComponent* Debug = GetOwner() ? GetOwner()->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr)
		{
			Debug->RecordEvent(TEXT("Attack cancel requested: dash"));
		}
#endif
		OnMovementRequested.Broadcast();
	}
	return !IsAttacking();
}

bool UTerComboComponent::RequestGuard()
{
	if (!CanDash())
	{
		return false;
	}
	if (IsAttacking())
	{
#if !UE_BUILD_SHIPPING
		if (UTerPlayerDebugComponent* Debug = GetOwner() ? GetOwner()->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr)
		{
			Debug->RecordEvent(TEXT("Attack cancel requested: guard"));
		}
#endif
		OnMovementRequested.Broadcast();
	}
	return !IsAttacking();
}

void UTerComboComponent::ResetCombo()
{
	ActiveDashWindows.Reset();
	bDashAllowedUntilAttackEnd = false;
	AttackHistory.Reset();
	PendingAbility = FGameplayAbilitySpecHandle();
	SetActionState(FGameplayTag(), FGameplayTagContainer());
}

void UTerComboComponent::SetActionState(FGameplayTag State, const FGameplayTagContainer& Windows)
{
	if (ActionState == State && ActionWindows == Windows)
	{
		return;
	}
	FTerPlayerActionStateMessage Message;
	Message.Character = GetOwner();
	Message.PreviousState = ActionState;
	Message.PreviousWindows = ActionWindows;
	Message.State = State;
	Message.Windows = Windows;
	ActionState = State;
	ActionWindows = Windows;

	if (!StateAbilitySystem.IsValid())
	{
		StateAbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	}
	if (UAbilitySystemComponent* AbilitySystem = StateAbilitySystem.Get())
	{
		FGameplayTagContainer PreviousTags = Message.PreviousWindows;
		if (Message.PreviousState.IsValid())
		{
			PreviousTags.AddTag(Message.PreviousState);
		}
		FGameplayTagContainer CurrentTags = Message.Windows;
		if (State.IsValid())
		{
			CurrentTags.AddTag(State);
		}
		FGameplayTagContainer RemovedTags = PreviousTags;
		RemovedTags.RemoveTags(CurrentTags);
		FGameplayTagContainer AddedTags = CurrentTags;
		AddedTags.RemoveTags(PreviousTags);
		AbilitySystem->RemoveLooseGameplayTags(RemovedTags);
		AbilitySystem->AddLooseGameplayTags(AddedTags);
	}
	if (GetWorld() && UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_Player_ActionStateChanged, Message);
	}
}

void UTerComboComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetCombo();
	Super::EndPlay(EndPlayReason);
}
