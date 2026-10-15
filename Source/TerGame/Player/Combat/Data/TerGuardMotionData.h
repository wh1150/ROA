#pragma once

#include "Engine/DataAsset.h"
#include "TerGuardMotionData.generated.h"

class UAnimMontage;

/**
 * Weapon-specific guard animations.
 * The guard hold pose and guard locomotion come from the shared AnimBP blend space, not from this asset.
 */
UCLASS(BlueprintType)
class TERGAME_API UTerGuardMotionData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 가드 시작 시 재생하는 몽타주입니다. 방어 판정은 즉시 켜지며, 이 애니메이션이 끝나기를 기다리지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	TObjectPtr<UAnimMontage> StartMontage = nullptr;

	/** 가드 해제 시 재생하는 몽타주입니다. 가드 해제 후 회복 구간을 지정하는 Guard Recovery 노티파이는 여기에 배치합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	TObjectPtr<UAnimMontage> EndMontage = nullptr;

	/** 퍼펙트 가드 성공 시 재생할 몽타주 목록입니다. 여러 개면 직전에 사용한 몽타주를 제외하고 무작위로 선택합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	TArray<TObjectPtr<UAnimMontage>> PerfectGuardMontages;

	/** 일반 가드 성공 시 무작위로 재생할 몽타주 목록입니다. 재생 중에는 가드 경직이 유지됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard")
	TArray<TObjectPtr<UAnimMontage>> GuardHitMontages;

	/** 실제 가드 버튼 입력 시점부터 퍼펙트 가드로 인정하는 시간(초)입니다. 가드 선딜이나 밀림 시간이 아니며, 몽타주 재생 속도와 무관합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard", meta=(ClampMin="0.0", Units="s"))
	float PerfectGuardDuration = 0.2f;

	/** 충격 강도가 최대가 되는 들어온 공격의 자세 피해량입니다. 충격 강도 = 자세 피해량 / 이 값(0~1). 강도가 높을수록 더 멀리 밀리고 가드 반응 애니메이션은 느려집니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.01"))
	float ImpactReferencePoiseDamage = 100.0f;

	/** 충격 강도가 최대일 때 사용하는 가드 반응 몽타주 재생 배율입니다. 1은 원래 속도이며, 작을수록 느리게 재생합니다. 일반 가드와 퍼펙트 가드 모두 적용됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.01"))
	float MinGuardPlayRate = 0.8f;

	/** 충격 강도가 0일 때 사용하는 가드 반응 몽타주 재생 배율입니다. 강도가 커질수록 Min Guard Play Rate에 가까워집니다. Min보다 작게 설정해도 실제로는 Min 이상을 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.01"))
	float MaxGuardPlayRate = 1.5f;

	/** 일반 가드 시 플레이어가 밀리는 최대 거리(cm)입니다. 실제 목표 거리는 이 값에 충격 강도를 곱합니다. 퍼펙트 가드는 추가로 Perfect Guard Pushback Multiplier를 곱합니다. 0이면 밀리지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.0", Units="cm"))
	float MaxGuardPushbackDistance = 60.0f;

	/** 가드 성공 후 밀림 이동에 걸리는 시간(초)입니다. 일반 가드와 퍼펙트 가드에 공통 적용되며, 같은 거리라면 짧을수록 빠르게 밀립니다. 0이면 밀림 이동을 적용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.0", Units="s"))
	float GuardPushbackDuration = 0.2f;

	/** 퍼펙트 가드 시 밀림 거리에 곱하는 배율입니다. 0이면 밀리지 않고, 1이면 같은 충격 강도의 일반 가드와 동일합니다. 예: 최대 거리 60cm, 강도 1, 배율 0.4이면 목표 거리는 24cm입니다. 판정 시간에는 영향을 주지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.0", ClampMax="1.0"))
	float PerfectGuardPushbackMultiplier = 0.5f;

	/** 가드 중 무기를 부착할 손 소켓 이름입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Weapon Presentation")
	FName ActionSocketName;

	/** 가드 중 선택한 부착 소켓의 로컬 좌표계에서 적용하는 무기의 추가 위치, 회전, 크기 보정입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Weapon Presentation")
	FTransform ActionRelativeTransform = FTransform::Identity;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
