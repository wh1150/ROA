#include "Boss/TerBossPatternSelectorComponent.h"

#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossAIController.h"
#include "Boss/Ability/TerBossAttackAbility.h"
#include "Boss/TerBossPatternData.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Engine/World.h"

UBossPatternSelectorComponent::UBossPatternSelectorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

float UBossPatternSelectorComponent::GetPatternWeight(const UBossPatternData* Pattern, float DistanceToTarget, EBossPatternPurpose Purpose, bool bCheckSpace) const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetOwner());
	UAbilitySystemComponent* ASC = Boss ? Boss->GetAbilitySystemComponent() : nullptr;
	if (!ASC || Boss->IsDead() || Boss->IsStaggered())
	{
		return 0.0f;
	}
	if (!Pattern || !IsPatternCooldownReady(Pattern) || Pattern->Purpose != Purpose || !Pattern->AbilityClass || !ASC->HasAllMatchingGameplayTags(Pattern->RequiredTags)
		|| ASC->HasAnyMatchingGameplayTags(Pattern->BlockedTags))
	{
		return 0.0f;
	}
	// 보스별 국면 규칙(예: 스토커 존 감독)이 막은 패턴은 후보가 아니다.
	if (const ABossAIController* Controller = Cast<ABossAIController>(Boss->GetController());
		Controller && !Controller->IsPatternAllowed(Pattern))
	{
		return 0.0f;
	}
	const UBossAttackAbility* Attack = Cast<UBossAttackAbility>(Pattern->AbilityClass->GetDefaultObject());
	// 해당 거리에서 준비 이동이 가능한 공격은 하드 범위 밖에서도 예약할 수 있다.
	const bool bCanPrepare = Attack && Attack->CanPrepareAtDistance(DistanceToTarget);
	if (!Pattern->IsInExecutionRange(DistanceToTarget) && !bCanPrepare
		&& !(Attack && Attack->CanWindupApproachAtDistance(Pattern, DistanceToTarget)))
	{
		return 0.0f;
	}

	FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(Pattern->AbilityClass);
	// DA의 재선택 제한과 별도로 GAS 비용/쿨다운 조건도 검사한다.
	if (!Spec || Spec->IsActive() || !Spec->Ability->CanActivateAbility(Spec->Handle, ASC->AbilityActorInfo.Get()))
	{
		return 0.0f;
	}
	if (bCheckSpace && Attack)
	{
		const ABossAIController* AI = Cast<ABossAIController>(Boss->GetController());
		const AActor* Target = AI ? AI->TargetActor.Get() : nullptr;
		if (const FSpatialFailure* Failure = SpatialFailures.Find(Pattern); Failure && IsValid(Target)
			&& GetWorld()->GetTimeSeconds() < Failure->RetryAt
			&& FVector::DistSquared2D(Boss->GetActorLocation(), Failure->BossLocation) < FMath::Square(150.0f)
			&& FVector::DistSquared2D(Target->GetActorLocation(), Failure->TargetLocation) < FMath::Square(200.0f)) { return 0.0f; }
		FString FailureReason;
		if (!Attack->CanExecuteInSpace(Boss, Target, Pattern, FailureReason)) { return 0.0f; }
	}

	const float OutsideDistance = FMath::Max(
		Pattern->IdealMinDistance - DistanceToTarget, DistanceToTarget - Pattern->IdealMaxDistance);
	const float DistanceScore = 1.0f - FMath::Clamp(OutsideDistance / FMath::Max(1.0f, Pattern->DistanceFalloff), 0.0f, 1.0f);
	float Penalty = RecentPatterns.Contains(Pattern) ? RecentPatternPenalty : 0.0f;
	if (Pattern->CategoryTag.IsValid() && !RecentPatterns.IsEmpty()
		&& RecentPatterns.Last()->CategoryTag == Pattern->CategoryTag)
	{
		Penalty += RecentPatternPenalty;
	}
	// 반복 감점이 낮은 점수의 모든 후보를 영구 소거하지 않게 비율로 줄인다.
	return FMath::Max(0.0f, Pattern->BaseUtility + Pattern->DistanceUtility * DistanceScore) / (1.0f + Penalty);
}

bool UBossPatternSelectorComponent::IsPatternAvailable(const UBossPatternData* Pattern, float DistanceToTarget, bool bCheckSpace) const
{
	return Pattern && GetPatternWeight(Pattern, DistanceToTarget, Pattern->Purpose, bCheckSpace) > 0.0f;
}

void UBossPatternSelectorComponent::RecordSpatialFailure(const UBossPatternData* Pattern)
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const ABossAIController* AI = Pawn ? Cast<ABossAIController>(Pawn->GetController()) : nullptr;
	if (Pattern && AI && IsValid(AI->TargetActor))
	{
		SpatialFailures.Add(Pattern, { GetOwner()->GetActorLocation(), AI->TargetActor->GetActorLocation(), GetWorld()->GetTimeSeconds() + 1.0 });
	}
}

UBossPatternData* UBossPatternSelectorComponent::SelectPattern(float DistanceToTarget, EBossPatternPurpose Purpose)
{
	if (RestPattern && RestEveryPatternCount > 0 && PatternsSinceRest >= RestEveryPatternCount
		&& GetPatternWeight(RestPattern, DistanceToTarget, Purpose) > 0.0f)
	{
		return RestPattern;
	}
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
		}
	}
	// 같은 계열의 개수가 많다는 이유만으로 확률이 커지지 않게 계열별 후보 수로 나눈다.
	// 계열을 평균 점수로 선택한 뒤 그 안에서 가중 선택하는 것과 같은 분포다.
	TMap<FGameplayTag, int32> CategoryCounts;
	for (const UBossPatternData* Candidate : Candidates) { ++CategoryCounts.FindOrAdd(Candidate->CategoryTag); }
	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
	{
		Weights[Index] /= CategoryCounts[Candidates[Index]->CategoryTag];
		TotalWeight += Weights[Index];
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
	if (Pattern && Pattern == RestPattern) { PatternsSinceRest = 0; }
	else if (Pattern && Pattern->Purpose == EBossPatternPurpose::Attack) { ++PatternsSinceRest; }
	if (Pattern && Pattern->CooldownTime > 0.0f)
	{
		NextAllowedTimes.Add(Pattern, GetWorld()->GetTimeSeconds() + Pattern->CooldownTime);
	}
	if (Pattern && RecentHistorySize > 0)
	{
		RecentPatterns.Add(Pattern);
		while (RecentPatterns.Num() > RecentHistorySize)
		{
			RecentPatterns.RemoveAt(0);
		}
	}
}

bool UBossPatternSelectorComponent::IsPatternCooldownReady(const UBossPatternData* Pattern) const
{
	const double* NextAllowed = NextAllowedTimes.Find(Pattern);
	return !NextAllowed || (GetWorld() && GetWorld()->GetTimeSeconds() >= *NextAllowed);
}
