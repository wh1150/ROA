#pragma once

#include "Components/ActorComponent.h"
#include "Boss/TerBossPatternData.h"
#include "TerBossPatternSelectorComponent.generated.h"

// 패턴을 예약할 때 가중치로 선택한다. 실행 성공 후에만 이력과 쿨다운을 갱신한다.
UCLASS(ClassGroup=(Boss), meta=(BlueprintSpawnableComponent))
class TERGAME_API UBossPatternSelectorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBossPatternSelectorComponent();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	TArray<TObjectPtr<UBossPatternData>> Patterns;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0"))
	int32 RecentHistorySize = 3;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0"))
	float RecentPatternPenalty = 0.5f;

	// 공격 패턴을 RestEveryPatternCount번 실행할 때마다 다음 선택으로 한 번 나간다. Patterns에는 넣지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Rest")
	TObjectPtr<UBossPatternData> RestPattern;

	// 0이면 사용하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Rest", meta=(ClampMin="0"))
	int32 RestEveryPatternCount = 0;

	UFUNCTION(BlueprintCallable, Category="Boss")
	UBossPatternData* SelectPattern(float DistanceToTarget, EBossPatternPurpose Purpose = EBossPatternPurpose::Attack);

	bool IsPatternAvailable(const UBossPatternData* Pattern, float DistanceToTarget, bool bCheckSpace = true) const;
	void RecordSpatialFailure(const UBossPatternData* Pattern);

	void RecordPattern(UBossPatternData* Pattern);
	bool IsPatternCooldownReady(const UBossPatternData* Pattern) const;

private:
	float GetPatternWeight(const UBossPatternData* Pattern, float DistanceToTarget, EBossPatternPurpose Purpose, bool bCheckSpace = true) const;
	struct FSpatialFailure
	{
		FVector BossLocation;
		FVector TargetLocation;
		double RetryAt;
	};
	TMap<TWeakObjectPtr<const UBossPatternData>, FSpatialFailure> SpatialFailures;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBossPatternData>> RecentPatterns;
	TMap<TWeakObjectPtr<const UBossPatternData>, double> NextAllowedTimes;
	int32 PatternsSinceRest = 0;
};
