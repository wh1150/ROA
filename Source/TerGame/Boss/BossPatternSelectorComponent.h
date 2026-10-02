#pragma once

#include "Components/ActorComponent.h"
#include "Boss/BossPatternData.h"
#include "BossPatternSelectorComponent.generated.h"

// 판단 때 후보 유무만 검사하고, 실행할 때 가중치로 선택한다. 실행 성공 후 이력을 남긴다.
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

	UFUNCTION(BlueprintCallable, Category="Boss")
	UBossPatternData* SelectPattern(float DistanceToTarget, EBossPatternPurpose Purpose = EBossPatternPurpose::Attack);

	bool HasAvailablePattern(float DistanceToTarget, EBossPatternPurpose Purpose) const;

	void RecordPattern(UBossPatternData* Pattern);
	bool IsPatternCooldownReady(const UBossPatternData* Pattern) const;

private:
	float GetPatternWeight(const UBossPatternData* Pattern, float DistanceToTarget, EBossPatternPurpose Purpose) const;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBossPatternData>> RecentPatterns;
	TMap<TWeakObjectPtr<const UBossPatternData>, double> NextAllowedTimes;
};
