#include "Player/Combat/CooperativeAttack/TerGameplayAbility_CooperativeAttack.h"

#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Fragment/TerItemFragment_BurstSlotUpgradeModule.h"
#include "Items/TerItemDefinition.h"
#include "Player/Combat/CooperativeAttack/TerCooperativeAttackActor.h"
#include "Player/Combat/CooperativeAttack/TerCooperativeAttackModuleData.h"
#include "Player/Combat/CooperativeAttack/TerCooperativeAttackPattern.h"
#include "Player/Component/TerEquipmentActorComponent.h"
#include "Player/Event/TerPlayerBurstEvents.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerGameplayAbility_CooperativeAttack)

UTerGameplayAbility_CooperativeAttack::UTerGameplayAbility_CooperativeAttack()
{
	EventTags.AddTag(TerPlayerEventTags::Burst_Used);
	EventTags.AddTag(TerPlayerEventTags::Attack_Timing);
	EventTags.AddTag(TerPlayerEventTags::Burst_FollowUp_Started);
	EventTags.AddTag(TerPlayerEventTags::Burst_Ended_Completed);
	EventTags.AddTag(TerPlayerEventTags::Burst_Ended_Cancelled);
}

bool UTerGameplayAbility_CooperativeAttack::StartScript(FName ItemRowName, FGameplayTag SetTag)
{
	const auto* Equipment = Cast<UTerEquipmentInstance>(GetSourceObject(CurrentSpecHandle, CurrentActorInfo));
	const UTerItemDefinition* Definition = Equipment ? Equipment->GetSourceItemDefinition() : nullptr;
	const auto* Fragment = Definition ? Definition->FindFragment<UTerItemFragment_BurstSlotUpgradeModule>() : nullptr;
	Module = Fragment ? Cast<UTerCooperativeAttackModuleData>(Fragment->Module.Get()) : nullptr;
	BurstNumber = Equipment ? TerEquipmentSlots::GetBurstNumber(Equipment->GetEquipmentSlot().SlotType) : 0;
	return Module && BurstNumber != 0;
}

void UTerGameplayAbility_CooperativeAttack::GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const
{
	if (!Module)
	{
		return;
	}
	if (Module->MainPattern)
	{
		Module->MainPattern->GetAnimationPaths(OutPaths);
	}
	for (const UTerCooperativeAttackPattern* Pattern : Module->FollowUpPatterns)
	{
		if (Pattern)
		{
			Pattern->GetAnimationPaths(OutPaths);
		}
	}
}

void UTerGameplayAbility_CooperativeAttack::HandleScriptEvent(FGameplayTag EventTag, const FGameplayEventData& Payload)
{
	if (Payload.Instigator.Get() != GetScriptAvatar())
	{
		return;
	}
	if (EventTag.MatchesTag(TerPlayerEventTags::Burst_Used))
	{
		bBurstActive = false;
		MotionPattern = nullptr;
		if (EventTag != TerPlayerBurstEvents::GetNumberedTag(TerPlayerEventTags::Burst_Used, BurstNumber))
		{
			return;
		}
		const auto* EquipmentActors = GetScriptAvatar()->FindComponentByClass<UTerEquipmentActorComponent>();
		ATerCooperativeAttackActor* Actor = EquipmentActors
			? Cast<ATerCooperativeAttackActor>(EquipmentActors->FindEquipmentActor(TerEquipmentActorTags::CooperativeAttack)) : nullptr;
		RequestedActor = Actor;
		if (Actor)
		{
			bBurstActive = true;
			MotionPattern = Module->MainPattern;
			Actor->PrepareAttack(MotionPattern, this);
		}
		return;
	}
	if (EventTag == TerPlayerBurstEvents::GetNumberedTag(TerPlayerEventTags::Burst_Ended_Completed, BurstNumber) ||
		EventTag == TerPlayerBurstEvents::GetNumberedTag(TerPlayerEventTags::Burst_Ended_Cancelled, BurstNumber))
	{
		// Ending a Burst only stops future requests; the actor finishes its own motion.
		bBurstActive = false;
		MotionPattern = nullptr;
		return;
	}
	ATerCooperativeAttackActor* Actor = RequestedActor.Get();
	if (!bBurstActive || !Actor || !Actor->IsRequestOwner(this))
	{
		bBurstActive = false;
		MotionPattern = nullptr;
		return;
	}
	if (EventTag == TerPlayerBurstEvents::GetNumberedTag(TerPlayerEventTags::Burst_FollowUp_Started, BurstNumber))
	{
		const int32 Stage = UTerPlayerEventLibrary::GetBurstFollowUpStage(Payload);
		MotionPattern = Stage > 0 ? Module->GetPattern(Stage - 1) : nullptr;
		Actor->PrepareAttack(MotionPattern, this);
	}
	else if (EventTag == TerPlayerEventTags::Attack_Timing && Payload.EventMagnitude == BurstNumber && MotionPattern)
	{
		Actor->RequestAttack(MotionPattern, this);
	}
}

void UTerGameplayAbility_CooperativeAttack::StopScript()
{
	if (ATerCooperativeAttackActor* Actor = RequestedActor.Get())
	{
		Actor->CancelRequests(this);
	}
	RequestedActor.Reset();
	MotionPattern = nullptr;
	Module = nullptr;
	BurstNumber = 0;
	bBurstActive = false;
}
