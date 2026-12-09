#include "TerComboComponent.h"
#include "TerChargeComboComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Items/TerItemTags.h"
#include "Character/TerCharacter.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "Player/TerPlayerActionStateMessage.h"
#include "Player/TerPlayerTags.h"
#include "TimerManager.h"

#if !UE_BUILD_SHIPPING
#include "Player/Component/TerPlayerDebugComponent.h"
#endif

UTerComboComponent::UTerComboComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerComboComponent::BeginPlay()
{
	Super::BeginPlay();
	if (ATerCharacter* Character = Cast<ATerCharacter>(GetOwner()))
	{
		Character->LandedDelegate.AddUniqueDynamic(this, &ThisClass::OnLanded);
	}
}

void UTerComboComponent::OnLanded(const FHitResult& Hit)
{
	if (bCurrentAttackAirborne)
	{
		bCurrentAttackAirborne = false;
		EndAirCombo();
	}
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
	const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	const UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	if (Input == ETerAttackInput::Weak)
	{
		if (Movement && Movement->IsFalling())
		{
			return NextAirAttackIndex == 0 ? TerItemTags::Equipment_Katana_JumpAttack : TerItemTags::Equipment_Katana_JumpAttack2;
		}
		const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
		// 콤보 중에는 스프린트 태그가 남아 있어도 대쉬 공격을 반복하지 않고 다음 콤보로 이어간다.
		// 약공 유예가 끝나고 버스트 유예만 남았으면 약공은 새 콤보로 본다.
		const bool bNewWeakCombo = AttackHistory.IsEmpty() || bWeakComboExpired;
		if (bNewWeakCombo && Movement && Movement->IsMovingOnGround() &&
			(Movement->CanDashAttack() || (AbilitySystem &&
				AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Locomotion_Sprint))))
		{
			return TerItemTags::Equipment_Katana_SprintAttack;
		}
		if (bWeakComboExpired)
		{
			return TerItemTags::Equipment_Katana_Attack1;
		}
		switch (AttackHistory.Num() % 4)
		{
		case 1: return TerItemTags::Equipment_Katana_Attack2;
		case 2: return TerItemTags::Equipment_Katana_Attack3;
		case 3: return TerItemTags::Equipment_Katana_Attack4;
		default: return TerItemTags::Equipment_Katana_Attack1;
		}
	}
	if (Movement && Movement->IsFalling())
	{
		return TerItemTags::Equipment_GreatSword_JumpStrongAttack;
	}
	switch (AttackHistory.Num())
	{
	case 1: return TerItemTags::Equipment_GreatSword_Burst1;
	case 2: return TerItemTags::Equipment_GreatSword_Burst2;
	case 3: return TerItemTags::Equipment_GreatSword_Burst3;
	case 4: return TerItemTags::Equipment_GreatSword_Burst4;
	default: return TerItemTags::Equipment_GreatSword_Attack1;
	}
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

void UTerComboComponent::BeginAttack(const ETerAttackInput AttackInput, const bool bAirAttack)
{
	if (bAirAttack || bCurrentAttackAirborne)
	{
		AttackHistory.Reset();
	}
	bCurrentAttackAirborne = bAirAttack;
	NextAirAttackIndex = bAirAttack && AttackInput == ETerAttackInput::Weak ? 1 - NextAirAttackIndex : 0;
	if (const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner()))
	{
		Character->GetTerCharacterMovement()->ConsumeDashAttack();
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ComboGraceTimer);
		World->GetTimerManager().ClearTimer(BurstGraceTimer);
	}
	if (AttackInput == ETerAttackInput::Weak && bWeakComboExpired)
	{
		RestartWeakCombo();
	}
	bWeakComboExpired = false;
	if (AttackInput == ETerAttackInput::Weak && AttackHistory.Num() == 4)
	{
		AttackHistory.Reset();
	}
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
		// CanMove 전에 플레이어가 대시/가드로 끊은 약공은 그때부터 버스트 유예를 센다.
		// Transition 이후면 끊은 타까지 기록하고, 이전이면 끊은 타만 빼고 앞 기록을 남긴다.
		UWorld* World = GetWorld();
		const bool bReachedTransition = ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_Transition);
		if (bWasCancelled && bPlayerCancelRequested && World && ComboGraceTime > 0.0f && !bCurrentAttackAirborne &&
			CurrentAttackInput == ETerAttackInput::Weak && !IsComboGraceActive() &&
			(bReachedTransition || !AttackHistory.IsEmpty()))
		{
			if (bReachedTransition)
			{
				AttackHistory.Add(CurrentAttackInput);
			}
			World->GetTimerManager().SetTimer(BurstGraceTimer, this, &ThisClass::OnBurstGraceExpired,
				FMath::Max(BurstGraceTime, ComboGraceTime), false);
		}
		// 유예 중 플레이어가 이동/대시/가드로 끊으면 약공 콤보만 끝내고 버스트는 남긴다.
		if ((!bWasCancelled || bPlayerCancelRequested) && IsComboGraceActive())
		{
			if (bWasCancelled)
			{
				ExpireWeakCombo();
			}
			ActiveDashWindows.Reset();
			bDashAllowedUntilAttackEnd = false;
			SetActionState(FGameplayTag(), FGameplayTagContainer());
			return FGameplayAbilitySpecHandle();
		}
		ResetCombo();
		return FGameplayAbilitySpecHandle();
	}

	const FGameplayAbilitySpecHandle NextAbility = PendingAbility;
	PendingAbility = FGameplayAbilitySpecHandle();
	// CanMove already recorded the attack or expired its history.
	if (!bCurrentAttackAirborne && CurrentAttackInput == ETerAttackInput::Weak &&
		!ActionWindows.HasTagExact(TerPlayerTags::Phase_Attack_CanMove))
	{
		AttackHistory.Add(CurrentAttackInput);
	}
	if (CurrentAttackInput == ETerAttackInput::Strong)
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
	const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
	if (bCurrentAttackAirborne && (!Character || !Character->GetTerCharacterMovement()->CanStartJumpAttack()))
	{
		return;
	}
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
	if (UWorld* World = GetWorld(); World && ComboGraceTime > 0.0f && CurrentAttackInput == ETerAttackInput::Weak)
	{
		if (!bCurrentAttackAirborne)
		{
			AttackHistory.Add(CurrentAttackInput);
		}
		World->GetTimerManager().SetTimer(ComboGraceTimer, this, &ThisClass::OnComboGraceExpired, ComboGraceTime, false);
		World->GetTimerManager().SetTimer(BurstGraceTimer, this, &ThisClass::OnBurstGraceExpired,
			FMath::Max(BurstGraceTime, ComboGraceTime), false);
	}
	else
	{
		AttackHistory.Reset();
	}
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
		TGuardValue<bool> CancelGuard(bPlayerCancelRequested, true);
		OnMovementRequested.Broadcast();
	}
	if (!IsAttacking() && IsComboGraceActive())
	{
		ExpireWeakCombo();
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

void UTerComboComponent::BeginDashWindow(const UTerAnimNotifyState_PlayerCanDash* Source)
{
	if (IsAttacking() && Source)
	{
		ActiveDashWindows.Add(Source);
		UpdateDashWindow();
	}
}

void UTerComboComponent::EndDashWindow(const UTerAnimNotifyState_PlayerCanDash* Source)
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
		TGuardValue<bool> CancelGuard(bPlayerCancelRequested, true);
		OnMovementRequested.Broadcast();
	}
	if (!IsAttacking() && IsComboGraceActive())
	{
		ExpireWeakCombo();
		// 대시 중에는 강공을 낼 수 없으므로 대시 시간만큼 버스트 유예를 늘린다.
		const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
		const UTerCharacterMovementProfile* Data = Character ? Character->GetTerCharacterMovement()->GetLocomotionData() : nullptr;
		if (UWorld* World = GetWorld(); World && Data && IsBurstGraceActive())
		{
			World->GetTimerManager().SetTimer(BurstGraceTimer, this, &ThisClass::OnBurstGraceExpired,
				World->GetTimerManager().GetTimerRemaining(BurstGraceTimer) + Data->DashDuration, false);
		}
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
		TGuardValue<bool> CancelGuard(bPlayerCancelRequested, true);
		OnMovementRequested.Broadcast();
	}
	if (!IsAttacking() && IsComboGraceActive())
	{
		ExpireWeakCombo();
	}
	return !IsAttacking();
}

bool UTerComboComponent::IsComboGraceActive() const
{
	const UWorld* World = GetWorld();
	return World && (World->GetTimerManager().IsTimerActive(ComboGraceTimer) || IsBurstGraceActive());
}

bool UTerComboComponent::IsBurstGraceActive() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimerManager().IsTimerActive(BurstGraceTimer);
}

void UTerComboComponent::ExpireWeakCombo()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ComboGraceTimer);
	}
	bWeakComboExpired = true;
}

void UTerComboComponent::RestartWeakCombo()
{
	AttackHistory.Reset();
}

void UTerComboComponent::OnComboGraceExpired()
{
	if (IsBurstGraceActive())
	{
		bWeakComboExpired = true;
		return;
	}
	OnBurstGraceExpired();
}

void UTerComboComponent::OnBurstGraceExpired()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ComboGraceTimer);
	}
	bWeakComboExpired = false;
	if (IsAttacking())
	{
		AttackHistory.Reset();
	}
	else
	{
		ResetCombo();
	}
}

void UTerComboComponent::EndAirCombo()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ComboGraceTimer);
		World->GetTimerManager().ClearTimer(BurstGraceTimer);
	}
	bWeakComboExpired = false;
	NextAirAttackIndex = 0;
	AttackHistory.Reset();
	PendingAbility = FGameplayAbilitySpecHandle();
}

void UTerComboComponent::ResetCombo()
{
	NextAirAttackIndex = 0;
	bCurrentAttackAirborne = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ComboGraceTimer);
		World->GetTimerManager().ClearTimer(BurstGraceTimer);
	}
	bWeakComboExpired = false;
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
		RefreshActionDetailTags();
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
	RefreshActionDetailTags();
	if (GetWorld() && UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_Player_ActionStateChanged, Message);
	}
}

void UTerComboComponent::SetCurrentAttackTag(const FGameplayTag& AttackTag, const bool bFollowUp)
{
	CurrentAttackTag = AttackTag;
	// e.g. Ter.Item.Equipment.GreatSword.Burst2.FollowUp: only when that tag is defined (no error otherwise)
	CurrentFollowUpTag = bFollowUp && AttackTag.IsValid()
		? FGameplayTag::RequestGameplayTag(FName(AttackTag.ToString() + TEXT(".FollowUp")), /*ErrorIfNotFound*/ false) : FGameplayTag();
	RefreshActionDetailTags();
}

void UTerComboComponent::GetActionDetailTags(FGameplayTagContainer& OutTags) const
{
	if (ActionState == TerPlayerTags::State_Action_Attack && CurrentAttackInput == ETerAttackInput::Strong)
	{
		OutTags.AddTag(TerPlayerTags::State_Action_Attack_Strong);
	}
	// the attack being played (e.g. Ter.Item.Equipment.GreatSword.Burst1): lets tag rules (wing) react per attack
	if (ActionState == TerPlayerTags::State_Action_Attack && CurrentAttackTag.IsValid())
	{
		OutTags.AddTag(CurrentAttackTag);
	}
	if (ActionState == TerPlayerTags::State_Action_Attack && CurrentFollowUpTag.IsValid())
	{
		OutTags.AddTag(CurrentFollowUpTag);
	}
}

void UTerComboComponent::RefreshActionDetailTags()
{
	FGameplayTagContainer Desired;
	GetActionDetailTags(Desired);
	if (Desired == AppliedDetailTags)
	{
		return;
	}
	if (!StateAbilitySystem.IsValid())
	{
		StateAbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	}
	if (UAbilitySystemComponent* AbilitySystem = StateAbilitySystem.Get())
	{
		FGameplayTagContainer Removed = AppliedDetailTags;
		Removed.RemoveTags(Desired);
		FGameplayTagContainer Added = Desired;
		Added.RemoveTags(AppliedDetailTags);
		AbilitySystem->RemoveLooseGameplayTags(Removed);
		AbilitySystem->AddLooseGameplayTags(Added);
		AppliedDetailTags = Desired;
	}
}

void UTerComboComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ATerCharacter* Character = Cast<ATerCharacter>(GetOwner()))
	{
		Character->LandedDelegate.RemoveDynamic(this, &ThisClass::OnLanded);
	}
	ResetCombo();
	Super::EndPlay(EndPlayReason);
}
