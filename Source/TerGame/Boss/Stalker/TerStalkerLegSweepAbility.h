#pragma once

#include "Boss/Stalker/TerStalkerAttackAbility.h"
#include "Boss/TerBossMontageSectionLoop.h"
#include "TerStalkerLegSweepAbility.generated.h"

// 스토커 앞다리 쓸기. 선딜 추적 구간(Tracking.Begin ~ Commit) 동안 타겟이 StrikePoint(다리가 내려찍는 지점)에
// 오도록 앞뒤좌우로 걷는다(몸 회전은 추적이 맡는다). 확정 뒤 판정 구간은 제자리.
// 애니는 선딜 동안 받침 다리 5개를 절차적 걸음(AnimLeg 0)으로 두어 걸을 때 발이 미끄러지지 않는다.
// 기본은 앞왼다리가 오른쪽 앞에 찍고 왼쪽으로 쓴다. 타겟이 오른쪽으로 갈 것 같으면(위치 + 속도 예측) 좌우 반전 몽타주
// (앞오른다리, 왼쪽 앞에 찍고 오른쪽으로 쓴다)를 쓴다. 빙빙 도는 플레이어가 쓸기 반대쪽으로 빠지지 못하게 한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UStalkerLegSweepAbility : public UStalkerAttackAbility
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void UpdateWindupApproach(float DeltaSeconds) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	// 다리가 내려찍는 지점(보스 기준 cm, X 앞, Y 오른쪽). PIE 측정: 판정 캡슐 중심이 앞 약 535, 오른쪽 약 25.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegSweep", meta=(Units="cm"))
	FVector2D StrikePoint = FVector2D(540.0f, 30.0f);

	// 맞춤 이동의 최대 속도. 0이면 움직이지 않는다. 속도는 남은 거리 ÷ 지금 추적 구간이 확정(Commit)될 때까지 남은
	// 시간이라, 멀면 빨리 가까우면 천천히 걸어 확정 순간에 도착한다(크런치 ChaseWarp와 같은 원리, 걷기 버전).
	// 선딜 안에 다 못 맞추면 확정 시점의 자리에서 찍는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegSweep", meta=(ClampMin="0", Units="cm/s"))
	float AlignSpeed = 400.0f;

	// 맞춤 걷기 중에만 걷기 최대 속도(MaxWalkSpeed, 시트 MoveSpeed)를 AlignSpeed까지 올린다. 끄면 AlignSpeed가
	// MaxWalkSpeed에서 막힌다. 걷기가 끝나거나 능력이 끝나면 원래 값으로 돌린다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegSweep")
	bool bAlignRaisesMaxWalkSpeed = false;

	virtual bool WalksDuringTracking() const override { return AlignSpeed > 0.0f; }

	// 이 거리 안이면 맞춘 것으로 보고 멈춘다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegSweep", meta=(ClampMin="0", Units="cm"))
	float AlignTolerance = 30.0f;

	// 확정(Commit) 뒤에도 이 시간 동안 거리 맞춤 걷기를 계속한다(몸 회전은 하지 않는다). 확정에서 타격까지 이 값을
	// 주면 타겟이 확정 뒤에 앞뒤로 움직여도 타격 순간까지 찍는 거리를 붙잡는다. 0이면 확정에서 멈춘다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegSweep", meta=(ClampMin="0", Units="s"))
	float AlignPastCommitTime = 0.0f;

	// 좌우 반전 몽타주(오른쪽으로 쓴다). 비어 있으면 늘 AttackMontage. StrikePoint의 Y도 반전해 쓴다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegSweep")
	TObjectPtr<UAnimMontage> MirrorMontage;

	// 쓸 방향을 정할 때 타겟 속도로 내다보는 시간(초). 0이면 지금 위치만 본다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegSweep", meta=(ClampMin="0", Units="s"))
	float SidePredictTime = 1.0f;

	// 몽타주에 이 이름의 섹션이 있으면 HoldLoopCount번 반복한 뒤 다음 섹션으로 넘어간다(발악 StompFrenzy: 부서진 앞다리가
	// 박힌 채 버둥대는 구간. 한 번이 약 3초라 4면 약 12초). 섹션이 없는 몽타주는 그대로 재생한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegSweep")
	FName HoldLoopSection = TEXT("Struggle");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LegSweep", meta=(ClampMin="1"))
	int32 HoldLoopCount = 4;

protected:
	virtual UAnimMontage* SelectAttackMontage(float TargetAngle) const override;

private:
	// 지금 재생 중인 몽타주에서 현재 추적 구간(끝 이벤트가 Commit인 Boss Gameplay Window)이 끝날 때까지 남은 시간. 없으면 -1.
	float GetTimeToCommit(const class ABossBaseCharacter* Boss) const;

	void RestoreMaxWalkSpeed(class ABossBaseCharacter* Boss);

	bool bAligning = false;
	float SavedMaxWalkSpeed = -1.0f;
	bool bMirror = false;
	bool bWasTracking = false;
	float AlignPastCommitLeft = 0.0f;
	FBossMontageSectionLoop HoldLoop;
	bool bHoldLoopStarted = false;
};
