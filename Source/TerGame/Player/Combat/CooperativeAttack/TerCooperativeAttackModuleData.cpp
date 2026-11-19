#include "Player/Combat/CooperativeAttack/TerCooperativeAttackModuleData.h"

#include "Player/Combat/CooperativeAttack/TerCooperativeAttackPattern.h"
#include "Player/Combat/CooperativeAttack/TerGameplayAbility_CooperativeAttack.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCooperativeAttackModuleData)

UTerCooperativeAttackModuleData::UTerCooperativeAttackModuleData()
{
	GrantedAbility = UTerGameplayAbility_CooperativeAttack::StaticClass();
	BurstPatterns.SetNum(4);
}

UTerCooperativeAttackPattern* UTerCooperativeAttackModuleData::GetPattern(const int32 BurstNumber, const int32 FollowUpIndex) const
{
	if (BurstNumber < 1 || BurstNumber > 4 || !BurstPatterns.IsValidIndex(BurstNumber - 1))
	{
		return nullptr;
	}
	const FTerCooperativeAttackBurstPatterns& Patterns = BurstPatterns[BurstNumber - 1];
	if (FollowUpIndex == INDEX_NONE)
	{
		return Patterns.MainPattern;
	}
	return Patterns.FollowUpPatterns.IsValidIndex(FollowUpIndex) ? Patterns.FollowUpPatterns[FollowUpIndex].Get() : nullptr;
}

void UTerCooperativeAttackModuleData::GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const
{
	for (const FTerCooperativeAttackBurstPatterns& Patterns : BurstPatterns)
	{
		if (Patterns.MainPattern)
		{
			Patterns.MainPattern->GetAnimationPaths(OutPaths);
		}
		for (const UTerCooperativeAttackPattern* Pattern : Patterns.FollowUpPatterns)
		{
			if (Pattern)
			{
				Pattern->GetAnimationPaths(OutPaths);
			}
		}
	}
}
