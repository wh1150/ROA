#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerGuardMotionData.generated.h"

class UAnimMontage;
class UCurveFloat;
class UNiagaraSystem;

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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard", meta=(ClampMin="0.0", Units="s", ToolTip="가드가 실제로 켜진 직후 공격 시작을 막는 시간입니다. 가드 판정과 퍼펙트 가드는 즉시 유지되며, 가드를 놓아도 남은 제한은 유지됩니다. 제한 중 공격 입력은 예약하지 않습니다. 0이면 제한하지 않습니다."))
	float AttackBlockDurationAfterGuard = 0.1f;

	/** 충격 강도가 최대가 되는 들어온 공격의 자세 피해량입니다. 충격 강도 = 자세 피해량 / 이 값(0~1). 강도가 높을수록 더 멀리, 오래 밀리고 가드 반응 애니메이션은 느려집니다. */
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

	/** 밀림 시간의 최솟값(초)입니다. 충격 강도로 계산한 시간이 이 값보다 짧으면 이 시간을 사용합니다. 최대 밀림 시간보다 크게 설정하면 최대값까지만 적용됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.0", Units="s"))
	float MinGuardPushbackDuration = 0.0f;

	/** 충격 강도가 최대일 때의 밀림 시간(초)입니다. 실제 시간은 이 값에 충격 강도(0~1)를 곱한 뒤 최소 밀림 시간 이상으로 제한합니다. 일반 가드와 퍼펙트 가드에 공통 적용되며, 0이면 밀림 이동을 적용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.0", Units="s"))
	float GuardPushbackDuration = 0.2f;

	/** X는 경과 시간 비율(0~1), Y는 누적 이동 거리 비율(0~1)입니다. (0,0)에서 (1,1)로 증가하도록 설정하며, 비워두면 등속으로 이동합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact")
	TObjectPtr<UCurveFloat> GuardPushbackCurve = nullptr;

	/** 퍼펙트 가드 시 밀림 거리에 곱하는 배율입니다. 0이면 밀리지 않고, 1이면 같은 충격 강도의 일반 가드와 동일합니다. 예: 최대 거리 60cm, 강도 1, 배율 0.4이면 목표 거리는 24cm입니다. 판정 시간에는 영향을 주지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Impact", meta=(ClampMin="0.0", ClampMax="1.0"))
	float PerfectGuardPushbackMultiplier = 0.5f;

	/** 일반 가드 중 Heavy.GuardKnockback(Ter.Combat.Reaction.Heavy.GuardKnockback) 공격을 막았을 때 가드 피격 몽타주 대신 재생합니다. 일반 Heavy는 일반 가드 피격입니다. 비우면 Heavy.GuardKnockback도 일반 가드 피격으로 처리합니다. 퍼펙트 가드에는 적용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Heavy")
	TObjectPtr<UAnimMontage> HeavyGuardHitMontage = nullptr;

	/** Heavy 가드 시 밀리는 거리(cm)입니다. 충격 강도와 무관한 고정값입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Heavy", meta=(ClampMin="0.0", Units="cm"))
	float HeavyGuardPushbackDistance = 600.0f;

	/** Heavy 가드 밀림 시간(초)입니다. 이 시간이 지나면 몽타주를 Heavy Guard End Section으로 넘깁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Heavy", meta=(ClampMin="0.0", Units="s"))
	float HeavyGuardPushbackDuration = 1.2f;

	/** Heavy 가드 밀림 그래프입니다. X는 경과 시간 비율(0~1), Y는 누적 이동 거리 비율(0~1)입니다. 비워두면 등속으로 이동합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Heavy")
	TObjectPtr<UCurveFloat> HeavyGuardPushbackCurve = nullptr;

	/** 밀림이 끝날 때 넘어갈 Heavy 가드 몽타주 섹션입니다. 그 전까지는 몽타주의 섹션 연결(예: Loop 반복)을 따릅니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Heavy")
	FName HeavyGuardEndSectionName = TEXT("End");

	/** Heavy 가드 밀림이 시작될 때 함께 재생할 카메라 이펙트들입니다(예: Offset + FOV). Heavy 가드 리액션이 끝나거나 가드가 해제되면 모두 중단합니다. 비우면 재생하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Heavy", meta=(Categories="Ter.Camera.Effect"))
	FGameplayTagContainer HeavyGuardCameraEffects;

	/** Complete heavy guard screen presentation. The old container is migration storage only. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Heavy", meta=(Categories="Ter.ScreenEffect"))
	FGameplayTag HeavyGuardScreenEffect;

	/** Heavy 가드 밀림이 시작될 때 각 발 소켓 위치에 한 번 터뜨리는 먼지입니다. 월드에 남고 발을 따라가지 않습니다. 비우면 생략합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Heavy|Dust")
	TObjectPtr<UNiagaraSystem> HeavyGuardDustBurstEffect = nullptr;

	/** Heavy 가드로 밀리는 동안 각 발 소켓에 붙여 재생하는 루프 먼지입니다. 밀림이 끝나면 비활성화되어 남은 파티클만 사라집니다. 파티클은 월드 공간(Local Space 끔)을 권장합니다. 비우면 생략합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Heavy|Dust")
	TObjectPtr<UNiagaraSystem> HeavyGuardDustLoopEffect = nullptr;

	/** 루프 먼지를 내는 시간(초)입니다. 밀림 시작부터 이 시간이 지나면 새 먼지 생성을 멈춥니다. 0이면 밀림이 끝날 때까지 냅니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Heavy|Dust", meta=(ClampMin="0.0", Units="s"))
	float HeavyGuardDustLoopDuration = 0.0f;

	/** 루프 먼지 생성이 멈춘 뒤 남은 파티클을 유지하는 최대 시간(초)입니다. 지나면 남은 파티클을 즉시 지웁니다. 0이면 파티클 수명대로 자연스럽게 사라집니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Heavy|Dust", meta=(ClampMin="0.0", Units="s"))
	float HeavyGuardDustFadeOutTime = 0.0f;

	/** 먼지를 붙일 본/소켓입니다. 보이는 메시(라이브 리타겟 대상)에 없으면 캐릭터 메시 기준으로 찾습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Heavy|Dust")
	TArray<FName> HeavyGuardDustSockets = { TEXT("foot_l"), TEXT("ball_r") };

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
