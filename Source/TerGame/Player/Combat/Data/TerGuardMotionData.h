#pragma once

#include "Engine/DataAsset.h"
#include "Curves/CurveFloat.h"
#include "GameplayTagContainer.h"
#include "TerGuardMotionData.generated.h"

class UAnimMontage;
class UCurveFloat;
class UNiagaraSystem;
class UTerAfterimagePreset;

/**
 * Weapon-specific guard animations.
 * The guard hold pose and guard locomotion come from the shared AnimBP blend space, not from this asset.
 */
UCLASS(BlueprintType)
class TERGAME_API UTerGuardMotionData : public UDataAsset
{
	GENERATED_BODY()

public:
	UTerGuardMotionData();

	/** 공격의 ReactionStage를 이 목록과 비교합니다. 등록된 리액션 태그의 하위 태그도 허용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="이동 허용 패링",
		meta=(Categories="Ter.Combat.Reaction", DisplayName="허용 공격 태그"))
	FGameplayTagContainer MovingParryAttackTags;

	bool AllowsMovingParry(FGameplayTag ReactionTag) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="일반 가드", meta=(DisplayName="막기 이펙트"))
	TObjectPtr<UNiagaraSystem> GuardHitEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="퍼펙트 가드", meta=(DisplayName="이펙트"))
	TObjectPtr<UNiagaraSystem> PerfectGuardEffect = nullptr;

	/** 이동 패링 허용 공격용입니다. 정지/이동 상태와 무관하며, 비우면 PerfectGuardEffect를 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="이동 허용 패링", meta=(DisplayName="이펙트"))
	TObjectPtr<UNiagaraSystem> MovingPerfectGuardEffect = nullptr;

	/** 탄환 퍼펙트 가드 전용입니다. 비우면 기존 퍼펙트 가드 이펙트를 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="원거리 퍼펙트 가드", meta=(DisplayName="이펙트"))
	TObjectPtr<UNiagaraSystem> RangedPerfectGuardEffect = nullptr;

	/** 비우면 공격자의 기존 탄환 트레일을 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="원거리 퍼펙트 가드|도탄", meta=(DisplayName="도탄 트레일"))
	TObjectPtr<UNiagaraSystem> BulletDeflectionTrailEffect = nullptr;

	/** 도탄이 바닥에 도착한 순간 추가하는 잔연기입니다. 비우면 생략합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="원거리 퍼펙트 가드|도탄", meta=(DisplayName="착탄 잔연기"))
	TObjectPtr<UNiagaraSystem> BulletDeflectionSmokeEffect = nullptr;

	/** 총알 반사 스킬로 되돌려 보낸 탄이 벽·바닥에 맞은 순간 재생합니다. 비우면 생략합니다. 트레일은 도탄 트레일을 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="원거리 퍼펙트 가드|반사", meta=(DisplayName="반사 탄 착탄 이펙트"))
	TObjectPtr<UNiagaraSystem> BulletReflectImpactEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="가드 브레이크", meta=(DisplayName="이펙트"))
	TObjectPtr<UNiagaraSystem> GuardBreakEffect = nullptr;

	/** 재생 중인 퍼가를 다음 퍼가로 교체할 때 남길 잔상의 수명과 외형입니다. 비우면 컴포넌트 기본값을 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="퍼펙트 가드|잔상", meta=(DisplayName="프리셋"))
	TObjectPtr<UTerAfterimagePreset> PerfectGuardAfterimagePreset;

	/** 켜면 교체되는 이전 몽타주의 ChainStart 포즈를 추출합니다. 끄거나 섹션이 없으면 현재 표시용 포즈를 캡처합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="퍼펙트 가드|잔상", meta=(DisplayName="ChainStart 포즈 사용"))
	bool bPerfectGuardAfterimageUseChainStart = false;

	/** 플레이어 로컬 기준 원 중심 위치입니다. X: 앞, Y: 오른쪽, Z: 위. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="퍼펙트 가드|잔상", meta=(DisplayName="위치 보정", Units="cm"))
	FVector PerfectGuardAfterimageOffset = FVector::ZeroVector;

	/** 원 중심에서 수평 원 내부에 무작위 배치할 반경입니다. 높이는 변하지 않으며, 0이면 중심에 생성합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="퍼펙트 가드|잔상", meta=(DisplayName="무작위 배치 반경", ClampMin="0.0", Units="cm"))
	float PerfectGuardAfterimageRandomRadius = 0.0f;

	/** 가드 시작 시 재생하는 몽타주입니다. 방어 판정은 즉시 켜지며, 이 애니메이션이 끝나기를 기다리지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="기본 가드", meta=(DisplayName="시작 몽타주"))
	TObjectPtr<UAnimMontage> StartMontage = nullptr;

	/** 가드 해제 시 재생하는 몽타주입니다. 가드 해제 후 회복 구간을 지정하는 Guard Recovery 노티파이는 여기에 배치합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="기본 가드", meta=(DisplayName="종료 몽타주"))
	TObjectPtr<UAnimMontage> EndMontage = nullptr;

	/** 정지 시 또는 이동 패링 비허용 공격에 사용하는 전신 모션입니다. 새 연속 퍼가는 Left부터 시작합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="퍼펙트 가드|전신 모션", meta=(DisplayName="왼쪽 몽타주 목록"))
	TArray<TObjectPtr<UAnimMontage>> PerfectGuardLeftMontages;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="퍼펙트 가드|전신 모션", meta=(DisplayName="오른쪽 몽타주 목록"))
	TArray<TObjectPtr<UAnimMontage>> PerfectGuardRightMontages;

	/** 좌·우 각 구간의 실제 시간 길이입니다. 첫 퍼가부터 Left/Right 구간을 반복하며 전신·상체가 시간을 공유합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="퍼펙트 가드", meta=(DisplayName="좌우 전환 시간", ClampMin="0.001", Units="s"))
	float PerfectGuardSideHoldDuration = 0.3f;

	/** 이동 패링 허용 공격을 이동 중 막을 때 사용하는 상체 모션입니다. 전신 모션과 좌우 순서를 공유합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="이동 허용 패링|이동 중 상체 모션", meta=(DisplayName="왼쪽 몽타주 목록"))
	TArray<TObjectPtr<UAnimMontage>> MovingPerfectGuardLeftMontages;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="이동 허용 패링|이동 중 상체 모션", meta=(DisplayName="오른쪽 몽타주 목록"))
	TArray<TObjectPtr<UAnimMontage>> MovingPerfectGuardRightMontages;

	/** Bullet perfect guards only. Empty restores the normal perfect-guard selection. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="원거리 퍼펙트 가드|탄환 절단")
	TArray<TObjectPtr<UAnimMontage>> BulletSliceMontages;

	/** Cosmetic halves flying past the defender; replaces the ground ricochet when configured. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="원거리 퍼펙트 가드|탄환 절단")
	TObjectPtr<UNiagaraSystem> BulletSliceEffect = nullptr;

	/** 일반 가드 성공 시 무작위로 재생할 몽타주 목록입니다. 재생 중에는 가드 경직이 유지됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="일반 가드", meta=(DisplayName="일반 피격 몽타주 목록"))
	TArray<TObjectPtr<UAnimMontage>> GuardHitMontages;

	/** Light 일반 가드의 상체 반응입니다. 경직과 밀림 없이 재생하며, 퍼펙트 가드는 별도의 좌우 그룹을 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="일반 가드", meta=(DisplayName="Light 피격 몽타주 목록"))
	TArray<TObjectPtr<UAnimMontage>> LightGuardHitMontages;

	/** 실제 가드 버튼 입력 시점부터 퍼펙트 가드로 인정하는 시간(초)입니다. 가드 선딜이나 밀림 시간이 아니며, 몽타주 재생 속도와 무관합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="퍼펙트 가드", meta=(DisplayName="판정 시간", ClampMin="0.0", Units="s"))
	float PerfectGuardDuration = 0.2f;

	/** 실제 시간 기준입니다. 0이면 퍼펙트 가드 슬로우를 사용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="퍼펙트 가드|슬로우", meta=(DisplayName="지속 시간", ClampMin="0.0", Units="s"))
	float PerfectGuardSlowMotionDuration = 0.35f;

	/** X: 진행 비율(0~1), Y: 기존 월드 시간 배율에 곱할 값입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="퍼펙트 가드|슬로우", meta=(DisplayName="시간 배율 커브"))
	FRuntimeFloatCurve PerfectGuardSlowMotionCurve;

	/** 이동 패링 허용 공격의 퍼가에 적용합니다. 정지/이동과 무관하며, 0이면 슬로우를 사용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="이동 허용 패링|슬로우", meta=(DisplayName="지속 시간", ClampMin="0.0", Units="s"))
	float MovingPerfectGuardSlowMotionDuration = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="이동 허용 패링|슬로우", meta=(DisplayName="시간 배율 커브"))
	FRuntimeFloatCurve MovingPerfectGuardSlowMotionCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="기본 가드", meta=(DisplayName="가드 직후 공격 제한 시간", ClampMin="0.0", Units="s", ToolTip="가드가 실제로 켜진 직후 공격 시작을 막는 시간입니다. 가드 판정과 퍼펙트 가드는 즉시 유지되며, 가드를 놓아도 남은 제한은 유지됩니다. 제한 중 공격 입력은 예약하지 않습니다. 0이면 제한하지 않습니다."))
	float AttackBlockDurationAfterGuard = 0.1f;

	/** 충격 강도가 최대가 되는 들어온 공격의 자세 피해량입니다. 충격 강도 = 자세 피해량 / 이 값(0~1). 강도가 높을수록 더 멀리, 오래 밀리고 가드 반응 애니메이션은 느려집니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="일반·퍼펙트 가드 충격", meta=(DisplayName="자세 피해 기준값", ClampMin="0.01"))
	float ImpactReferencePoiseDamage = 100.0f;

	/** 충격 강도가 최대일 때 사용하는 가드 반응 몽타주 재생 배율입니다. 1은 원래 속도이며, 작을수록 느리게 재생합니다. 일반 가드와 퍼펙트 가드 모두 적용됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="일반·퍼펙트 가드 충격|몽타주 재생 속도", meta=(DisplayName="최소 배율", ClampMin="0.01"))
	float MinGuardPlayRate = 0.8f;

	/** 충격 강도가 0일 때 사용하는 가드 반응 몽타주 재생 배율입니다. 강도가 커질수록 Min Guard Play Rate에 가까워집니다. Min보다 작게 설정해도 실제로는 Min 이상을 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="일반·퍼펙트 가드 충격|몽타주 재생 속도", meta=(DisplayName="최대 배율", ClampMin="0.01"))
	float MaxGuardPlayRate = 1.5f;

	/** 일반 가드 시 플레이어가 밀리는 최대 거리(cm)입니다. 실제 목표 거리는 이 값에 충격 강도를 곱합니다. 퍼펙트 가드는 추가로 Perfect Guard Pushback Multiplier를 곱합니다. 0이면 밀리지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="일반·퍼펙트 가드 충격|밀림", meta=(DisplayName="최대 거리", ClampMin="0.0", Units="cm"))
	float MaxGuardPushbackDistance = 60.0f;

	/** 밀림 시간의 최솟값(초)입니다. 충격 강도로 계산한 시간이 이 값보다 짧으면 이 시간을 사용합니다. 최대 밀림 시간보다 크게 설정하면 최대값까지만 적용됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="일반·퍼펙트 가드 충격|밀림", meta=(DisplayName="최소 시간", ClampMin="0.0", Units="s"))
	float MinGuardPushbackDuration = 0.0f;

	/** 충격 강도가 최대일 때의 밀림 시간(초)입니다. 실제 시간은 이 값에 충격 강도(0~1)를 곱한 뒤 최소 밀림 시간 이상으로 제한합니다. 일반 가드와 퍼펙트 가드에 공통 적용되며, 0이면 밀림 이동을 적용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="일반·퍼펙트 가드 충격|밀림", meta=(DisplayName="최대 시간", ClampMin="0.0", Units="s"))
	float GuardPushbackDuration = 0.2f;

	/** X는 경과 시간 비율(0~1), Y는 누적 이동 거리 비율(0~1)입니다. (0,0)에서 (1,1)로 증가하도록 설정하며, 비워두면 등속으로 이동합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="일반·퍼펙트 가드 충격|밀림", meta=(DisplayName="이동 커브"))
	TObjectPtr<UCurveFloat> GuardPushbackCurve = nullptr;

	/** 퍼펙트 가드 시 밀림 거리에 곱하는 배율입니다. 0이면 밀리지 않고, 1이면 같은 충격 강도의 일반 가드와 동일합니다. 예: 최대 거리 60cm, 강도 1, 배율 0.4이면 목표 거리는 24cm입니다. 판정 시간에는 영향을 주지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="일반·퍼펙트 가드 충격|밀림", meta=(DisplayName="퍼펙트 가드 거리 배율", ClampMin="0.0", ClampMax="1.0"))
	float PerfectGuardPushbackMultiplier = 0.5f;

	/** GuardKnockback 공격의 넉백 모션입니다. Forced 또는 퍼펙트 가드 전용 공격은 퍼펙트 가드 성공 시에도 적용합니다. 비우면 기존 가드 반응을 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="가드 넉백", meta=(DisplayName="몽타주"))
	TObjectPtr<UAnimMontage> HeavyGuardHitMontage = nullptr;

	/** Heavy 가드 시 밀리는 거리(cm)입니다. 충격 강도와 무관한 고정값입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="가드 넉백|밀림", meta=(DisplayName="고정 거리", ClampMin="0.0", Units="cm"))
	float HeavyGuardPushbackDistance = 600.0f;

	/** Heavy 가드 밀림 시간(초)입니다. 이 시간이 지나면 몽타주를 Heavy Guard End Section으로 넘깁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="가드 넉백|밀림", meta=(DisplayName="지속 시간", ClampMin="0.0", Units="s"))
	float HeavyGuardPushbackDuration = 1.2f;

	/** Heavy 가드 밀림 그래프입니다. X는 경과 시간 비율(0~1), Y는 누적 이동 거리 비율(0~1)입니다. 비워두면 등속으로 이동합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="가드 넉백|밀림", meta=(DisplayName="이동 커브"))
	TObjectPtr<UCurveFloat> HeavyGuardPushbackCurve = nullptr;

	/** 밀림이 끝날 때 넘어갈 Heavy 가드 몽타주 섹션입니다. 그 전까지는 몽타주의 섹션 연결(예: Loop 반복)을 따릅니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="가드 넉백", meta=(DisplayName="종료 섹션 이름"))
	FName HeavyGuardEndSectionName = TEXT("End");

	/** Complete heavy guard screen presentation. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="가드 넉백", meta=(DisplayName="화면 효과", Categories="Ter.ScreenEffect"))
	FGameplayTag HeavyGuardScreenEffect;

	/** Heavy 가드 밀림이 시작될 때 각 발 소켓 위치에 한 번 터뜨리는 먼지입니다. 월드에 남고 발을 따라가지 않습니다. 비우면 생략합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="가드 넉백|먼지", meta=(DisplayName="시작 이펙트"))
	TObjectPtr<UNiagaraSystem> HeavyGuardDustBurstEffect = nullptr;

	/** Heavy 가드로 밀리는 동안 각 발 소켓에 붙여 재생하는 루프 먼지입니다. 밀림이 끝나면 비활성화되어 남은 파티클만 사라집니다. 파티클은 월드 공간(Local Space 끔)을 권장합니다. 비우면 생략합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="가드 넉백|먼지", meta=(DisplayName="밀림 중 루프 이펙트"))
	TObjectPtr<UNiagaraSystem> HeavyGuardDustLoopEffect = nullptr;

	/** 먼지를 붙일 본/소켓입니다. 보이는 메시(라이브 리타겟 대상)에 없으면 캐릭터 메시 기준으로 찾습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="가드 넉백|먼지", meta=(DisplayName="발 본·소켓 목록"))
	TArray<FName> HeavyGuardDustSockets = { TEXT("foot_l"), TEXT("ball_r") };

	/** 가드 중 무기를 부착할 손 소켓 이름입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="무기 부착", meta=(DisplayName="손 소켓 이름"))
	FName ActionSocketName;

	/** 가드 중 선택한 부착 소켓의 로컬 좌표계에서 적용하는 무기의 추가 위치, 회전, 크기 보정입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="무기 부착", meta=(DisplayName="위치·회전·크기 보정"))
	FTransform ActionRelativeTransform = FTransform::Identity;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
