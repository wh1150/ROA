#include "World/Objective/TerObjectiveSignal.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Combat/TerCombatDefenseMessage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerActionStateMessage.h"
#include "Player/TerPlayerAttackMessage.h"
#include "Player/TerPlayerTags.h"

bool FTerObjectiveSignal::IsValid() const
{
	switch (Source)
	{
	case ETerObjectiveSignalSource::GameplayEvent:
	case ETerObjectiveSignalSource::ActionStateMessage:
		return Tag.IsValid();
	case ETerObjectiveSignalSource::DefenseMessage:
		return StaticEnum<ETerDamageDefenseResult>()->IsValidEnumValue(static_cast<int64>(DefenseResult));
	case ETerObjectiveSignalSource::AttackStartedMessage:
		return StaticEnum<ETerAttackType>()->IsValidEnumValue(static_cast<int64>(AttackType));
	default:
		return false;
	}
}

bool UTerObjectiveSignalObserver::Start(
	APlayerController* InPlayer, const FTerObjectiveSignal& Signal, FSimpleDelegate OnSignal)
{
	Stop();
	if (!IsValid(InPlayer) || !InPlayer->HasAuthority() || !IsValid(InPlayer->GetPawn())
		|| !Signal.IsValid() || !OnSignal.IsBound() || !UGameplayMessageSubsystem::HasInstance(InPlayer))
	{
		return false;
	}
	Player = InPlayer;
	Definition = Signal;
	SignalDelegate = MoveTemp(OnSignal);
	UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(InPlayer);
	switch (Signal.Source)
	{
	case ETerObjectiveSignalSource::GameplayEvent:
		ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(InPlayer->GetPawn());
		if (!ASC.IsValid())
		{
			Stop();
			return false;
		}
		EventTags.AddTag(Signal.Tag);
		EventHandle = ASC->AddGameplayEventTagContainerDelegate(EventTags,
			FGameplayEventTagMulticastDelegate::FDelegate::CreateUObject(this, &ThisClass::HandleEvent));
		break;
	case ETerObjectiveSignalSource::DefenseMessage:
		MessageHandle = Messages.RegisterListener(TerCombatGameplayTags::Message_Defense, this, &ThisClass::HandleDefense);
		break;
	case ETerObjectiveSignalSource::ActionStateMessage:
		MessageHandle = Messages.RegisterListener(TerPlayerTags::Message_Player_ActionStateChanged, this, &ThisClass::HandleState);
		break;
	case ETerObjectiveSignalSource::AttackStartedMessage:
		MessageHandle = Messages.RegisterListener(TerPlayerTags::Message_Player_AttackStarted, this, &ThisClass::HandleAttack);
		break;
	default:
		Stop();
		return false;
	}
	return true;
}

void UTerObjectiveSignalObserver::Stop()
{
	SignalDelegate.Unbind();
	MessageHandle.Unregister();
	if (UAbilitySystemComponent* Component = ASC.Get())
	{
		Component->RemoveGameplayEventTagContainerDelegate(EventTags, EventHandle);
	}
	EventHandle.Reset();
	EventTags.Reset();
	ASC.Reset();
	Player.Reset();
}

void UTerObjectiveSignalObserver::BeginDestroy()
{
	Stop();
	Super::BeginDestroy();
}

bool UTerObjectiveSignalObserver::IsPlayerActor(const AActor* Actor) const
{
	return Player.IsValid() && Actor && Actor == Player->GetPawn();
}

void UTerObjectiveSignalObserver::Emit()
{
	// Completion can synchronously stop this observer and unbind the member delegate.
	const FSimpleDelegate Callback = SignalDelegate;
	Callback.ExecuteIfBound();
}

void UTerObjectiveSignalObserver::HandleEvent(FGameplayTag Tag, const FGameplayEventData* Data)
{
	// Hierarchical: a parent such as Attack.Ended.Completed counts every attack type child (D128).
	if (Data && Player.IsValid() && Tag.MatchesTag(Definition.Tag))
	{
		Emit();
	}
}

void UTerObjectiveSignalObserver::HandleDefense(FGameplayTag Channel, const FTerCombatDefenseMessage& Message)
{
	if (IsPlayerActor(Message.Defender) && Message.DefenseResult == Definition.DefenseResult)
	{
		Emit();
	}
}

void UTerObjectiveSignalObserver::HandleState(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message)
{
	if (IsPlayerActor(Message.Character) && Message.State == Definition.Tag && Message.PreviousState != Message.State)
	{
		Emit();
	}
}

void UTerObjectiveSignalObserver::HandleAttack(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message)
{
	if (IsPlayerActor(Message.Character) && Message.AttackType == Definition.AttackType)
	{
		Emit();
	}
}
