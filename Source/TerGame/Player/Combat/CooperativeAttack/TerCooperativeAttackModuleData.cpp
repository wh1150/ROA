#include "Player/Combat/CooperativeAttack/TerCooperativeAttackModuleData.h"

#include "Player/Combat/CooperativeAttack/TerCooperativeAttackPattern.h"
#include "Player/Combat/CooperativeAttack/TerGameplayAbility_CooperativeAttack.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCooperativeAttackModuleData)

UTerCooperativeAttackModuleData::UTerCooperativeAttackModuleData()
{
	GrantedAbility = UTerGameplayAbility_CooperativeAttack::StaticClass();
}

UTerCooperativeAttackPattern* UTerCooperativeAttackModuleData::GetPattern(const int32 FollowUpIndex) const
{
	if (FollowUpIndex == INDEX_NONE)
	{
		return MainPattern;
	}
	return FollowUpPatterns.IsValidIndex(FollowUpIndex) ? FollowUpPatterns[FollowUpIndex].Get() : nullptr;
}

void UTerCooperativeAttackModuleData::GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const
{
	if (MainPattern)
	{
		MainPattern->GetAnimationPaths(OutPaths);
	}
	for (const UTerCooperativeAttackPattern* Pattern : FollowUpPatterns)
	{
		if (Pattern)
		{
			Pattern->GetAnimationPaths(OutPaths);
		}
	}
}
