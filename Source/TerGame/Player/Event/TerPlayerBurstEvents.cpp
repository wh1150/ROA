#include "Player/Event/TerPlayerBurstEvents.h"

#include "Items/TerItemTags.h"
#include "Player/Event/TerPlayerEventTags.h"

int32 TerPlayerBurstEvents::GetNumber(const FGameplayTag AttackTag)
{
	const FGameplayTag Tags[] = { TerItemTags::Equipment_GreatSword_Burst1, TerItemTags::Equipment_GreatSword_Burst2,
		TerItemTags::Equipment_GreatSword_Burst3, TerItemTags::Equipment_GreatSword_Burst4 };
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Tags); ++Index)
	{
		if (AttackTag == Tags[Index]) return Index + 1;
	}
	return 0;
}

FGameplayTag TerPlayerBurstEvents::GetNumberedTag(const FGameplayTag Event, const int32 Number)
{
	if (Number < 1 || Number > 4) return Event;
	const FGameplayTag Tags[][5] = {
		{ TerPlayerEventTags::Burst_Used, TerPlayerEventTags::Burst_Used_1, TerPlayerEventTags::Burst_Used_2, TerPlayerEventTags::Burst_Used_3, TerPlayerEventTags::Burst_Used_4 },
		{ TerPlayerEventTags::Burst_Ended_Completed, TerPlayerEventTags::Burst_Ended_Completed_1, TerPlayerEventTags::Burst_Ended_Completed_2, TerPlayerEventTags::Burst_Ended_Completed_3, TerPlayerEventTags::Burst_Ended_Completed_4 },
		{ TerPlayerEventTags::Burst_Ended_Cancelled, TerPlayerEventTags::Burst_Ended_Cancelled_1, TerPlayerEventTags::Burst_Ended_Cancelled_2, TerPlayerEventTags::Burst_Ended_Cancelled_3, TerPlayerEventTags::Burst_Ended_Cancelled_4 },
		{ TerPlayerEventTags::Burst_Hit, TerPlayerEventTags::Burst_Hit_1, TerPlayerEventTags::Burst_Hit_2, TerPlayerEventTags::Burst_Hit_3, TerPlayerEventTags::Burst_Hit_4 },
		{ TerPlayerEventTags::Burst_Kill, TerPlayerEventTags::Burst_Kill_1, TerPlayerEventTags::Burst_Kill_2, TerPlayerEventTags::Burst_Kill_3, TerPlayerEventTags::Burst_Kill_4 },
		{ TerPlayerEventTags::Burst_FollowUp_Started, TerPlayerEventTags::Burst_FollowUp_Started_1, TerPlayerEventTags::Burst_FollowUp_Started_2, TerPlayerEventTags::Burst_FollowUp_Started_3, TerPlayerEventTags::Burst_FollowUp_Started_4 },
		{ TerPlayerEventTags::Burst_ChargeStarted, TerPlayerEventTags::Burst_ChargeStarted_1, TerPlayerEventTags::Burst_ChargeStarted_2, TerPlayerEventTags::Burst_ChargeStarted_3, TerPlayerEventTags::Burst_ChargeStarted_4 },
		{ TerPlayerEventTags::Burst_ChargeCompleted, TerPlayerEventTags::Burst_ChargeCompleted_1, TerPlayerEventTags::Burst_ChargeCompleted_2, TerPlayerEventTags::Burst_ChargeCompleted_3, TerPlayerEventTags::Burst_ChargeCompleted_4 },
	};
	for (const auto& Row : Tags)
	{
		if (Event == Row[0]) return Row[Number];
	}
	return FGameplayTag();
}
