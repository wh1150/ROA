#pragma once

#include "Components/ActorComponent.h"
#include "BossPatternSelectorComponent.generated.h"

class UBossPatternData;

// 공격할 때만 평가한다. 선택과 실제 실행을 분리하고, 실행 성공 후 이력을 남긴다.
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
	UBossPatternData* SelectPattern(float DistanceToTarget);

	void RecordPattern(UBossPatternData* Pattern);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBossPatternData>> RecentPatterns;
};
