#include "TerGameplayAbility_Attack.h"

#include "AbilitySystemComponent.h"
#include "Items/TerItemInstance.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Event/TerPlayerBurstEvents.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/TerPlayerState.h"

FGameplayEventData UTerGameplayAbility_Attack::MakeAttackEventData() const
{
	FGameplayEventData Event;
	Event.Instigator = GetAvatarActorFromActorInfo();
	if (const UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo()) ASC->GetOwnedGameplayTags(Event.InstigatorTags);
	if (AttackContext.AttackTag.IsValid()) Event.InstigatorTags.AddTag(AttackContext.AttackTag);
	const UTerAttackMotionData* Data = AttackContext.AttackData.Get();
	Event.InstigatorTags.AddTag(Data && Data->AttackType == ETerAttackType::Burst ? TerPlayerEventTags::AttackType_Burst.GetTag() :
		Data && Data->AttackType == ETerAttackType::Strong ? TerPlayerEventTags::AttackType_Strong.GetTag() : TerPlayerEventTags::AttackType_Weak.GetTag());
	Event.OptionalObject = GetAttackWeapon();
	Event.EventMagnitude = TerPlayerBurstEvents::GetNumber(AttackContext.AttackTag);
	return Event;
}

FGameplayTag UTerGameplayAbility_Attack::GetAttackEndEventTag(const bool bCompleted, const ETerAttackType AttackType)
{
	switch (AttackType)
	{
	case ETerAttackType::Strong:
		return bCompleted ? TerPlayerEventTags::Attack_Ended_Completed_Strong.GetTag() : TerPlayerEventTags::Attack_Ended_Cancelled_Strong.GetTag();
	case ETerAttackType::Burst:
		return bCompleted ? TerPlayerEventTags::Attack_Ended_Completed_Burst.GetTag() : TerPlayerEventTags::Attack_Ended_Cancelled_Burst.GetTag();
	default:
		return bCompleted ? TerPlayerEventTags::Attack_Ended_Completed_Weak.GetTag() : TerPlayerEventTags::Attack_Ended_Cancelled_Weak.GetTag();
	}
}

void UTerGameplayAbility_Attack::NotifyAttackStarted()
{
	bAttackEndEventPending = true;
	const FGameplayEventData Event = MakeAttackEventData();
	const int32 Number = static_cast<int32>(Event.EventMagnitude);
	const bool bSendBurst = Number > 0 && !bBurstUseEventSent;
	if (bSendBurst) bBurstUseEventSent = true;
	const int32 FollowUpStage = FollowUpState.NextIndex;
	const bool bSendFollowUp = Number > 0 && FollowUpStage > LastFollowUpEventStage;
	if (bSendFollowUp) LastFollowUpEventStage = FollowUpStage;
	if (Number > 0) bBurstExecutionStarted = true;
	AActor* Owner = GetOwningActorFromActorInfo();
	UTerPlayerEventLibrary::SendPlayerGameplayEvent(Owner, TerPlayerEventTags::Attack_Started, Event);
	if (!IsActive()) return;
	if (bSendBurst)
	{
		UTerPlayerEventLibrary::SendPlayerGameplayEvent(Owner,
			TerPlayerBurstEvents::GetNumberedTag(TerPlayerEventTags::Burst_Used, Number), Event);
	}
	if (bSendFollowUp)
	{
		FGameplayEventData FollowUpEvent = Event;
		auto* Details = new FTerPlayerBurstEventData();
		Details->FollowUpStage = FollowUpStage;
		FollowUpEvent.TargetData.Add(Details);
		UTerPlayerEventLibrary::SendPlayerGameplayEvent(Owner,
			TerPlayerBurstEvents::GetNumberedTag(TerPlayerEventTags::Burst_FollowUp_Started, Number), FollowUpEvent);
	}
}

void UTerGameplayAbility_Attack::NotifyBurstCharge(const FGameplayTag EventTag)
{
	const FGameplayEventData Event = MakeAttackEventData();
	UTerPlayerEventLibrary::SendPlayerGameplayEvent(GetOwningActorFromActorInfo(),
		TerPlayerBurstEvents::GetNumberedTag(EventTag, static_cast<int32>(Event.EventMagnitude)), Event);
}

const UTerItemInstance* UTerGameplayAbility_Attack::GetAttackWeapon() const
{
	const ATerPlayerState* Player = Cast<ATerPlayerState>(GetOwningActorFromActorInfo());
	if (const UTerEquipmentManagerComponent* Equipment = Player ? Player->GetEquipmentManagerComponent() : nullptr)
	{
		return Equipment->GetEquippedItem(AttackContext.EquipmentSlot);
	}
	return nullptr;
}
