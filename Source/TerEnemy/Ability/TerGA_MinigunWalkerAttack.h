#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/TerGameplayAbility.h"
#include "TerGA_MinigunWalkerAttack.generated.h"

struct FTerCombatReactionResult;
struct FHitResult;
class ATerCharacter;
class ATerMinigunWalkerCharacter;

UENUM()
enum class ETerMinigunAttackPhase : uint8
{
	SpinUp,     // 총을 든 채 총열 예열. 조준 AO 가 플레이어를 따라가고, 플레이어가 정면 밖이면 하체 Turn 으로 먼저 돈다(한 번).
	            // 돈 뒤 바닥 전조(선, 원거리면 부채꼴도)를 전조 시간 동안 보이고, 끝나는 순간 쏜다.
	Firing,     // 사격. 조준 AO 가 총구가 가리키던 곳에서 플레이어로 서서히 돈 뒤 따라간다
};

/**
 * Minigun Walker 사격 한 번(총을 든 상태에서 예열 → 사격 시간 동안 연사 → 멈춤). 총은 내리지 않는다(캐릭터가 인식 동안 들고 있음).
 * 시작할 때 패턴을 고른다(SelectPattern): 회전 사격 조건이 아니면 플레이어 수평 거리가 각 패턴의 MinDistance 이상인 것 중
 * Weight 비율로 무작위(캐릭터 Combat|Pattern).
 *  - 근거리: 총구 방향 선 전조(NearFireWarningLength 까지 자람, FireWarningDuration) → 첫 탄에 선을 끄고 FireDuration 사격
 *  - 원거리: 부채꼴 + 선 전조(부채꼴 끝까지, FarFireWarningDuration) → 둘 다 남긴 채 FarFireDuration 사격, 선은 조준 방향을 따라감.
 *           0.1초마다 플레이어가 부채꼴 안인지 확인: 전조 중 벗어나면 전조를 끄고 FarFireRetryDelay 뒤 원거리를 뺀 패턴 중 다시 고르고,
 *           사격 중 벗어나면 FarFireLeaveGraceTime 동안 더 쏜 뒤 멈춘다(그 안에 돌아오면 계속).
 *  - 휩쓸기(추적 없음): 부채꼴 전조(추적 선 없음) → SweepDuration 동안 부채꼴 끝↔끝을 SweepCount 번 왕복하며 정면 높이(플레이어 상체)로
 *           부채꼴 반지름까지 쏨. 실제 탄 궤적이 맞아야 피격.
 *  - 회전 사격(SpinFirePattern 으로 골림, 등 뒤 연속 피격 요청 ShouldStartSpinFire, 또는 사격 중 등 뒤 연속 피격 → SwitchToSpinFire): 원형 전조(SpinFireWarningDuration) →
 *           상체 조준을 고정한 채 하체 몽타주로 3바퀴 돌며 연사. 약피격 반응 없음(강피격은 끊음), 회전이 끝나면 Enemy_MinigunHeatVent.
 * 끝나는 이유를 StateTree 이벤트로 보낸다:
 *  - 사격 시간 끝·부채꼴 이탈: Enemy_MinigunHeatVent → 옆으로 이동 후 다시 사격
 *  - 가려진 채 LoseTargetDelay: Enemy_TargetLost
 * 약한 경직은 사격을 멈춘 채 유지했다가 재개하고, 그 밖의 반응은 GA 를 끝낸다.
 */
UCLASS()
class TERENEMY_API UTerGA_MinigunWalkerAttack : public UTerGameplayAbility {
	GENERATED_BODY()

public:
	UTerGA_MinigunWalkerAttack();
	void SetAttackDamage(float InDamage, float InPoiseDamage);
	void AbortAttackGA();
	bool CanPauseForHitReaction() const;
	void PauseForHitReaction();
	// 등 뒤 연속 피격: 진행 중인 사격(전조·사격)을 멈추고 회전 사격 전조부터 다시 시작한다. 이미 회전 사격이면 false.
	bool SwitchToSpinFire();
	bool IsSpinMode() const { return bSpinMode; }

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	void ScheduleTick();
	void TickAttack();
	// GA 가 시작한 Turn 이 끝났는지 확인하고, 플레이어가 허용 각도 밖이면 Turn 을 시작한다. 도는 중이거나 Turn 을 시작했으면 true.
	bool UpdateFacingTurn(ATerMinigunWalkerCharacter& Enemy);
	void BeginShooting(ATerMinigunWalkerCharacter& Enemy);
	// 회전 사격 시작: 지금 상체 조준(몸 기준 각도·높이)을 고정한 채 하체 360° 회전 몽타주를 튼다. 몽타주가 없으면 일반 근거리 사격.
	void BeginSpinShooting(ATerMinigunWalkerCharacter& Enemy);
	// 회전 사격 높이(SpinAimPitch): 총구 선이 바닥의 TargetRadius(몸 중심부터)에 닿도록
	void UpdateSpiralPitch(const ATerMinigunWalkerCharacter& Enemy, float TargetRadius);
	void UpdateAimPoint(ATerMinigunWalkerCharacter& Enemy, float DeltaTime);
	// 조준점 → 조준 목표(AimTargetRotation). 총열 오차 보정도 쌓는다.
	void ApplyAim(ATerMinigunWalkerCharacter& Enemy, float DeltaTime);
	void UpdateFiringTurn(ATerMinigunWalkerCharacter& Enemy);
	void FireOnce(ATerMinigunWalkerCharacter& Enemy);
	// 회전 사격 탄: 산탄처럼 탄착 원(SpinFireHitRadius) 안으로 퍼지는 연출 탄 + 탄착 원이 쓸고 지나간 띠로 피해 판정
	void FireSpinShot(ATerMinigunWalkerCharacter& Enemy);
	// DamageScale: 피해에 곱하는 배율(휩쓸기 SweepDamageScale)
	void ApplyShotHit(ATerMinigunWalkerCharacter& Enemy, ATerCharacter& HitPlayerRef, const FHitResult& Hit, const FVector& ShotDirection, float DamageScale = 1.f);
	void PlayShotTrail(ATerMinigunWalkerCharacter& Enemy, const FVector& MuzzleStart, const FVector& TraceEnd, const FVector& ShotDirection, bool bHit, const FHitResult& Hit) const;
	// 휩쓸기 탄: 부채꼴 반지름 지점(플레이어 상체 높이)을 향해 쏘고, 실제 탄 궤적이 맞으면 피격
	void FireAreaShot(ATerMinigunWalkerCharacter& Enemy, float ShotYaw);
	// 휩쓸기: 부채꼴 Yaw 방향 반지름 지점(플레이어 상체 높이)으로 조준 목표를 둔다
	void AimAreaYaw(ATerMinigunWalkerCharacter& Enemy, float Yaw) const;
	FVector GetAreaPoint(const ATerMinigunWalkerCharacter& Enemy, float Yaw) const;
	// 휩쓸기 총구 방향(yaw). Elapsed = 첫 탄부터 지난 시간(전조 중에는 0 = 시작 방향)
	float GetAreaYaw(const ATerMinigunWalkerCharacter& Enemy, double Elapsed) const;
	// 플레이어 거리로 패턴을 고른다(bSpinMode·bFarMode·bSweepMode). 거리 조건에 맞는 패턴이 없으면 false.
	// bExcludeFar: 원거리 전조 중 부채꼴 이탈 뒤 다시 고를 때 원거리 사격은 후보에서 뺀다.
	bool SelectPattern(ATerMinigunWalkerCharacter& Enemy, bool bExcludeFar = false);
	// 원거리 전조 중 부채꼴 이탈: 전조를 끄고 FarFireRetryDelay 뒤 다시 고른다
	void StartPatternRetry(ATerMinigunWalkerCharacter& Enemy);
	// 원거리 사격: 조준점을 부채꼴 각도 안(끝 각도)으로 제한
	void ClampAimPointToFan(const ATerMinigunWalkerCharacter& Enemy);
	void FinishWithEvent(FGameplayTag InEndEvent);
	void ResumeAfterHitReaction();
	// 원거리: 플레이어가 부채꼴 밖인지 0.1초마다 확인(FanCheckTimerHandle). 전조 중이면 다시 고르기, 사격 중이면 유예 뒤 멈춤.
	void CheckPlayerInFan();
	// 전조 선을 진행도(0~1)만큼 깐다: 근거리는 총구 방향, 원거리는 부채꼴 꼭짓점에서 FarTarget 쪽.
	void UpdateWarningLine(ATerMinigunWalkerCharacter& Enemy, const FVector& FarTarget, float Progress) const;
	float GetWarningDuration(const ATerMinigunWalkerCharacter& Enemy) const;

	UFUNCTION()
	void HandleReactionFinished(FTerCombatReactionResult Result);

	TWeakObjectPtr<ATerMinigunWalkerCharacter> ActiveEnemy;
	TWeakObjectPtr<ATerCharacter> TargetPlayer;

	FTimerHandle TickTimerHandle;
	FTimerHandle ResumeAfterReactionTimerHandle;
	FTimerHandle FanCheckTimerHandle;
	bool bFarMode = false;            // 원거리 사격(부채꼴 + 추적 선)
	bool bSweepMode = false;          // 휩쓸기(부채꼴 왕복, 추적 없음)
	float SweepDirection = 1.f;       // 첫 휩쓸기 방향(+1 = 왼쪽 끝 → 오른쪽 끝)
	bool bReselectPending = false;    // 원거리 전조 중 부채꼴 이탈 → ReselectTime 에 패턴을 다시 고른다
	double ReselectTime = 0.0;
	double FanOutsideStartTime = -1.0;   // 원거리 사격 중 플레이어가 부채꼴 밖으로 나간 시각(-1 = 안)
	bool bSpinMode = false;           // 회전 사격(ShouldStartSpinFire). 원형 전조 → 3바퀴 돌며 연사
	float SpinAimRelativeYaw = 0.f;   // 회전 사격 동안 고정하는 몸 기준 조준 각도
	float SpinAimPitch = 0.f;
	FVector SpinPrevHitCenter = FVector::ZeroVector;   // 지난 회전 사격 탄의 탄착 중심(피해 판정 띠의 시작)
	bool bHasSpinPrevHitCenter = false;
	FVector FanApex = FVector::ZeroVector;   // 부채꼴 꼭짓점(전조 시작 때 몸 중심)
	float FanYaw = 0.f;                // 부채꼴 방향(전조 시작 때 플레이어 쪽)
	ETerMinigunAttackPhase Phase = ETerMinigunAttackPhase::SpinUp;
	FGameplayTag EndEvent;
	bool bPausedByHitReaction = false;
	bool bSendCompletionEvent = true;
	bool bStepTurning = false;   // GA 가 시작한 Turn 몽타주로 도는 중(정면 맞추기·사격 중)
	int32 FacingTurnCount = 0;   // 사격 전 플레이어 쪽으로 돈 횟수
	float Damage = 0.f;
	float PoiseDamage = 0.f;
	float ShotAccumulator = 0.f;
	double LastTickTime = 0.0;
	double FiringStartTime = 0.0;
	double SpinSoundEndTime = 0.0;   // 예열이 끝나는 시각(첫 탄 최소 시각)
	bool bFireWarningStarted = false;
	double FireWarningEndTime = 0.0;  // 전조가 끝나는 시각(첫 탄)
	double AimPoseReadyTime = 0.0;
	double HiddenStartTime = -1.0;
	// 총구→플레이어 시야(CanSeeTarget) 결과. 트레이스는 VisibilityCheckInterval 마다 한 번만 한다.
	bool bTargetVisible = true;
	double NextVisibilityCheckTime = 0.0;
	FVector WalkInStart = FVector::ZeroVector;     // 첫 조준점(사격 시작 순간 총구가 가리키는 곳, 플레이어 거리)
	FVector AimPoint = FVector::ZeroVector;        // 현재 논리 조준점
	FVector PlayerAimLocation = FVector::ZeroVector;
};
