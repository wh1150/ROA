#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerBossPatternData.generated.h"

class UGameplayAbility;

UENUM(BlueprintType)
enum class EBossPatternPurpose : uint8
{
	Attack,
	Reposition
};

// 선택 기준만 보관한다. Montage/판정/공격 고유 준비 이동은 Ability에 둔다.
UCLASS(BlueprintType)
class TERGAME_API UBossPatternData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	FName PatternID;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="0"))
	float Damage = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="0"))
	float PoiseDamage = 0.0f;

	/** Default stage for melee contacts and MissileBurst missiles; AI Attack Trace Notify intervals may override it. Unspecified = Light. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Reaction", meta=(Categories="Ter.Combat.Reaction"))
	FGameplayTag ReactionStage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	EBossPatternPurpose Purpose = EBossPatternPurpose::Attack;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	FGameplayTag CategoryTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pattern")
	TSubclassOf<UGameplayAbility> AbilityClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Selection", meta=(ClampMin="0"))
	float BaseUtility = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Selection", meta=(ClampMin="0"))
	float DistanceUtility = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Selection", meta=(ClampMin="0"))
	float IdealMinDistance = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Selection", meta=(ClampMin="0"))
	float IdealMaxDistance = 300.0f;

	// 이상적 거리 밖에서 점수가 완만하게 줄어드는 거리 폭.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Selection", meta=(ClampMin="1"))
	float DistanceFalloff = 500.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Selection")
	bool bUseHardRange = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Selection", meta=(EditCondition="bUseHardRange", ClampMin="0"))
	float HardMinDistance = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Selection", meta=(EditCondition="bUseHardRange", ClampMin="0"))
	float HardMaxDistance = 1500.0f;

	// 실행 성공 시점부터 적용되는 패턴별 재선택 제한. 0이면 기존 GA 쿨다운만 사용한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Selection", meta=(ClampMin="0"))
	float CooldownTime = 0.0f;

	// -1이면 보스 공통 허용각을 사용한다. 공격을 예약한 뒤 이 각도까지 정렬한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Selection", meta=(ClampMin="-1", ClampMax="180"))
	float StartFacingTolerance = -1.0f;

	bool IsInExecutionRange(float Distance) const
	{
		return bUseHardRange ? Distance >= HardMinDistance && Distance <= HardMaxDistance
			: Distance >= FMath::Max(0.0f, IdealMinDistance - DistanceFalloff) && Distance <= IdealMaxDistance + DistanceFalloff;
	}

	// Phase 태그도 여기에 넣는다. 쿨다운/Ability 자체 조건은 GAS가 판정한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Selection")
	FGameplayTagContainer RequiredTags;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Selection")
	FGameplayTagContainer BlockedTags;
};
