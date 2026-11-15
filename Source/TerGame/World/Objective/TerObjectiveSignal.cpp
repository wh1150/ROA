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
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "World/Objective/TerObjectiveTags.h"
#include "World/Objective/TerObjectiveTargetComponent.h"
#include "World/Objective/TerObjectiveTargetMessages.h"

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
	case ETerObjectiveSignalSource::TargetReached:
	case ETerObjectiveSignalSource::InteractionCompleted:
	case ETerObjectiveSignalSource::TargetKilled:
	case ETerObjectiveSignalSource::SpawnedEnemyDefeated:
		return true;
	case ETerObjectiveSignalSource::ItemUsed:
		if (ItemFilter == ETerObjectiveItemFilter::Definition)
		{
			return !ItemDefinition.IsNull();
		}
		return ItemFilter == ETerObjectiveItemFilter::Category && ItemCategory.IsValid();
	default:
		return false;
	}
}

bool UTerObjectiveSignalObserver::Start(
	APlayerController* InPlayer, const FTerObjectiveSignal& Signal, FSimpleDelegate OnSignal, FName InTargetId)
{
	Stop();
	if (!IsValid(InPlayer) || !InPlayer->HasAuthority() || !IsValid(InPlayer->GetPawn())
		|| !Signal.IsValid() || !OnSignal.IsBound() || !UGameplayMessageSubsystem::HasInstance(InPlayer))
	{
		return false;
	}
	Player = InPlayer;
	Definition = Signal;
	TargetId = InTargetId;
	SignalDelegate = MoveTemp(OnSignal);
	UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(InPlayer);
	switch (Signal.Source)
	{
	case ETerObjectiveSignalSource::GameplayEvent:
	case ETerObjectiveSignalSource::TargetKilled:
	case ETerObjectiveSignalSource::ItemUsed:
		ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(InPlayer->GetPawn());
		if (!ASC.IsValid())
		{
			Stop();
			return false;
		}
		if (Signal.Source == ETerObjectiveSignalSource::TargetKilled)
		{
			EventTags.AddTag(TerPlayerEventTags::Kill);
		}
		else if (Signal.Source == ETerObjectiveSignalSource::ItemUsed)
		{
			EventTags.AddTag(TerPlayerEventTags::Item_Used);
		}
		else
		{
			EventTags.AddTag(Signal.Tag);
		}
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
	case ETerObjectiveSignalSource::TargetReached:
	case ETerObjectiveSignalSource::InteractionCompleted:
	case ETerObjectiveSignalSource::SpawnedEnemyDefeated:
		MessageHandle = Messages.RegisterListener(TerObjectiveTags::TargetSignal, this, &ThisClass::HandleTarget);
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
	if (!Data || !Player.IsValid())
	{
		return;
	}
	if (Definition.Source == ETerObjectiveSignalSource::TargetKilled)
	{
		if (Tag == TerPlayerEventTags::Kill && !TargetId.IsNone()
			&& UTerObjectiveTargetComponent::GetTargetIds(Data->Target).Contains(TargetId))
		{
			Emit();
		}
		return;
	}
	if (Definition.Source == ETerObjectiveSignalSource::ItemUsed)
	{
		const UTerItemInstance* Item = Cast<UTerItemInstance>(Data->OptionalObject);
		const UTerItemDefinition* UsedDefinition = Item ? Item->GetDefinition() : nullptr;
		if (Tag != TerPlayerEventTags::Item_Used || !UsedDefinition)
		{
			return;
		}
		const bool bMatches = Definition.ItemFilter == ETerObjectiveItemFilter::Definition
			? Definition.ItemDefinition.ToSoftObjectPath() == FSoftObjectPath(UsedDefinition)
			: UsedDefinition->ItemCategory.MatchesTag(Definition.ItemCategory);
		if (bMatches)
		{
			Emit();
		}
		return;
	}

	// Hierarchical: a parent such as Attack.Ended.Completed counts every attack type child (D128).
	if (Data && Player.IsValid() && Tag.MatchesTag(Definition.Tag))
	{
		Emit();
	}
}

void UTerObjectiveSignalObserver::HandleTarget(FGameplayTag Channel, const FTerObjectiveTargetSignalMessage& Message)
{
	if (!Player.IsValid() || Message.World != Player->GetWorld()
		|| Message.Source != Definition.Source || TargetId.IsNone() || Message.TargetId != TargetId)
	{
		return;
	}
	if (Message.Source == ETerObjectiveSignalSource::SpawnedEnemyDefeated || IsPlayerActor(Message.PlayerPawn))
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
