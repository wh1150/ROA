#include "Boss/BossPatternSelectorComponent.h"

#include "Boss/BossBaseCharacter.h"
#include "Boss/BossPatternData.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"

UBossPatternSelectorComponent::UBossPatternSelectorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

float UBossPatternSelectorComponent::GetPatternWeight(const UBossPatternData* Pattern, float DistanceToTarget, EBossPatternPurpose Purpose) const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetOwner());
	UAbilitySystemComponent* ASC = Boss ? Boss->GetAbilitySystemComponent() : nullptr;
	if (!ASC || Boss->IsDead() || Boss->IsStaggered())
	{
		return 0.0f;
	}
	if (!Pattern || Pattern->Purpose != Purpose || !Pattern->AbilityClass || !ASC->HasAllMatchingGameplayTags(Pattern->RequiredTags)
		|| ASC->HasAnyMatchingGameplayTags(Pattern->BlockedTags))
	{
		return 0.0f;
	}
	if (Pattern->bUseHardRange && (DistanceToTarget < Pattern->HardMinDistance || DistanceToTarget > Pattern->HardMaxDistance))
	{
		return 0.0f;
	}

	FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(Pattern->AbilityClass);
	// 같은 Ability를 동시에 두 번 실행하지 않는다. 쿨다운은 GAS만 관리한다.
	if (!Spec || Spec->IsActive() || !Spec->Ability->CanActivateAbility(Spec->Handle, ASC->AbilityActorInfo.Get()))
	{
		return 0.0f;
	}

	const float OutsideDistance = FMath::Max(
		Pattern->IdealMinDistance - DistanceToTarget, DistanceToTarget - Pattern->IdealMaxDistance);
	const float DistanceScore = 1.0f - FMath::Clamp(OutsideDistance / FMath::Max(1.0f, Pattern->DistanceFalloff), 0.0f, 1.0f);
	const float Penalty = RecentPatterns.Contains(Pattern) ? RecentPatternPenalty : 0.0f;
	return FMath::Max(0.0f, Pattern->BaseUtility + Pattern->DistanceUtility * DistanceScore - Penalty);
}

bool UBossPatternSelectorComponent::HasAvailablePattern(float DistanceToTarget, EBossPatternPurpose Purpose) const
{
	for (const UBossPatternData* Pattern : Patterns)
	{
		if (GetPatternWeight(Pattern, DistanceToTarget, Purpose) > 0.0f)
		{
			return true;
		}
	}
	return false;
}

UBossPatternData* UBossPatternSelectorComponent::SelectPattern(float DistanceToTarget, EBossPatternPurpose Purpose)
{
	TArray<UBossPatternData*> Candidates;
	TArray<float> Weights;
	float TotalWeight = 0.0f;
	for (UBossPatternData* Pattern : Patterns)
	{
		const float Weight = GetPatternWeight(Pattern, DistanceToTarget, Purpose);
		if (Weight > 0.0f)
		{
			Candidates.Add(Pattern);
			Weights.Add(Weight);
			TotalWeight += Weight;
		}
	}

	float Draw = FMath::FRand() * TotalWeight;
	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
	{
		Draw -= Weights[Index];
		if (Draw <= 0.0f)
		{
			return Candidates[Index];
		}
	}
	return Candidates.IsEmpty() ? nullptr : Candidates.Last();
}

void UBossPatternSelectorComponent::RecordPattern(UBossPatternData* Pattern)
{
	if (Pattern && RecentHistorySize > 0)
	{
		RecentPatterns.Add(Pattern);
		while (RecentPatterns.Num() > RecentHistorySize)
		{
			RecentPatterns.RemoveAt(0);
		}
	}
}
