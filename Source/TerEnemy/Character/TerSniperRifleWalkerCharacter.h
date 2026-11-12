// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "TerWalkerCharacter.h"
#include "TerSniperRifleWalkerCharacter.generated.h"

class UTerRifleEnemyMontageData;
class UNiagaraSystem;
class UNiagaraComponent;
class UTerGA_SniperWalkerAttack;
class ATerSniperWalkerBullet;

/**
 * 배치된 자리에서 이동하지 않는 저격 Walker.
 * 미발견 상태에서는 배치 정면 기준으로 상체만 돌려 주변을 살피고, 발견 상태에서는 공격 GA 가 조준·경고·격발을 맡는다.
 * 레이저는 항상 표시하며 캐릭터가 소유한다.
 */
UCLASS()
class TERENEMY_API ATerSniperRifleWalkerCharacter : public ATerWalkerCharacter {
	GENERATED_BODY()

public:
	ATerSniperRifleWalkerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	virtual bool StartAttack() override;
	virtual bool IsAttackActive() const override;
	virtual void CancelCombatAbilities() override;
	virtual bool CanDodge() const override { return false; }
	virtual bool ShouldJoinSquad() const override { return false; }
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	virtual void OnTurnMontageEnded(UAnimMontage* Montage, bool bInterrupted) override;

	// --------- 조준 (Rifle Walker 와 같은 AO 기준점·총열 보정 방식) ---------
	void UpdateAimOffset(float DeltaTime);
	void InitializeAimReference(const FVector& MuzzleStart, const FVector& MuzzleDirection);
	FRotator GetAimPoseRotation(const FVector& AimPoint, float AimYaw) const;
	FVector GetAimReferenceLocation(float AimYaw) const;
	void UpdateAimFeedback(const FVector& MuzzleStart, const FVector& MuzzleDirection);
	bool GetPlayerAimLocation(FVector& OutLocation) const;
	bool GetMuzzleRay(FVector& OutStart, FVector& OutDirection) const;
	UAnimMontage* GetFireMontage() const;
	void PlayMuzzleFlash(const FVector& ShotDirection);

	// --------- 감지 ---------
	bool IsTargetInDetectRange() const;
	bool CanSeeTarget() const;
	bool IsTrackingSuspended() const;
	bool IsTargetSprinting() const;

	// --------- 미발견 상태 (배치 정면 기준 랜덤 조준) ---------
	void BeginSearchAim(bool bFaceHome);
	void TickSearchAim(float DeltaTime);

	// --------- 몸 회전 ---------
	bool TryTurnTowardYaw(float TargetYaw);

	// --------- 레이저 ---------
	void RequestLaserUpdate();
	void HoldAim(float DeltaTime);
	void SetLaserWarningProgress(float Progress);
	void SetLaserVisible(bool bVisible);
	void FadeOutLaserWarning();

	// --------- 격발 간격 ---------
	bool IsFireReady() const;
	void MarkFired();

	UTerGA_SniperWalkerAttack* GetActiveSniperAttackGA() const;
	bool ShouldPreserveAttackForReaction(const FTerCombatReactionResult& Result) const;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TArray<TObjectPtr<UNiagaraSystem>> MuzzleFlashSystems;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TObjectPtr<UNiagaraSystem> LaserVFX;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper")
	TSubclassOf<ATerSniperWalkerBullet> BulletClass;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (Units = "cm", ClampMin = "0.0"))
	float DetectRadius = 5000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (Units = "cm", ClampMin = "0.0"))
	float LaserLength = 5000.f;

	// 감지 범위 이탈·가려짐 후 미발견 상태로 돌아가기까지의 대기 시간
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (Units = "s", ClampMin = "0.0"))
	float LoseTargetDelay = 2.f;

	// 플레이어가 가려진 뒤 레이저가 장애물에 막힐 때까지 더 따라가는 최대 시간. 레이저가 허공에서 끝나지 않게 한다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (Units = "s", ClampMin = "0.0"))
	float OccludedTrackDuration = 0.5f;

	// 레이저와 에임이 닿아 있을 때 경고 진행도가 0→1 로 오르는 시간
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (Units = "s", ClampMin = "0.01"))
	float WarningDuration = 2.f;

	// 경고 진행도가 1 이 된 뒤 레이저를 켜고 끄는 간격. 켜짐·꺼짐을 3회 반복하고 4번째로 켜질 때 격발한다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (Units = "s", ClampMin = "0.01"))
	float WarningBlinkInterval = 0.2f;

	// 플레이어가 Sprint 를 시작한 뒤 조준 추적을 멈추는 시간. 이후에는 Sprint 중에도 따라간다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (Units = "s", ClampMin = "0.0"))
	float SprintSuspendDuration = 1.f;

	// 경고 진행도를 0 으로 낮추는 지수 보간 속도
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (ClampMin = "0.0"))
	float WarningDecaySpeed = 10.f;

	// 격발 사이 최소 간격
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (Units = "s", ClampMin = "0.0"))
	float FireInterval = 7.f;

	// 레이저와 에임이 플레이어에 닿았다고 보는 오차
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (Units = "deg", ClampMin = "0.0"))
	float AimOnTargetTolerance = 0.5f;

	// 발견 직후·재추적 시 조준을 플레이어로 돌리는 지수 보간 속도. 남은 각도가 클수록 빠르게 돈다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (ClampMin = "0.0"))
	float AimAcquireInterpSpeed = 4.f;

	// 플레이어가 몸 정면에서 이 각도 이상 벗어나면 Turn 애니로 몸을 돌린다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "180.0"))
	float TurnTriggerAngle = 60.f;

	// 초기 정면으로 돌아갈 때 이 각도 이하면 Turn 애니 없이 맞춘다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Sniper", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "90.0"))
	float MinHomeTurnAngle = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Search", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "90.0"))
	float SearchYawRange = 45.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Search", meta = (Units = "s", ClampMin = "0.0"))
	float SearchIntervalMin = 3.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Search", meta = (Units = "s", ClampMin = "0.0"))
	float SearchIntervalMax = 5.f;

	// 미발견 상태 최대 회전 속도
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Search", meta = (Units = "deg", ClampMin = "0.0"))
	float SearchTurnSpeed = 45.f;

	// 미발견 상태 회전의 지수 보간 속도. 목표에 가까워질수록 느려진다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Search", meta = (ClampMin = "0.0"))
	float SearchInterpSpeed = 3.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	bool bAimOffsetEnabled = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	FRotator AimWorldRotation = FRotator::ZeroRotator; // 고정 사격 기준점과 포즈 보정을 반영한 AO용 월드 방향

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	FVector AimTargetWorldLocation = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	float ContinuousAimYaw = 0.f; // 끊지 않고 이어 가는 몸 기준 조준 각도(AO yaw). ±180 을 넘으면 AO 는 등 뒤 포즈에 머문다. 최대 ±(180 + TurnTriggerAngle).

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	float AimFeedbackYaw = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	float AimFeedbackPitch = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "cm"))
	float TargetAimHeightOffset = 5.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim")
	FName TargetAimBone = TEXT("spine_05");

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg"))
	float AimYawCorrection = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg"))
	float AimPitchCorrection = 0.f;

	// 실제 총열 방향 오차를 포즈 갱신마다 반영하는 비율
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AimFeedbackGain = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg"))
	float MaxAimFeedbackAngle = 15.f;

	// 총구에서 이보다 가까운 조준점은 방향이 불안정하므로 보정값을 유지만 한다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "cm"))
	float AimFeedbackMinDistance = 100.f;

	// 근접 시 조준점을 기준점에서 이 수평 거리 이상 앞으로 민다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "cm", ClampMin = "0.0"))
	float MinAimDistance = 250.f;

	// 조준 피치 한도
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "90.0"))
	float MaxAimPitch = 45.f;

	bool bTurning = false;
	bool bLaserBlockedByWorld = false;
	bool bLaserHitTarget = false;
	float LaserWarningProgress = 0.f;
protected:
	virtual void InitAbilitySystemComponent() override;
	virtual bool ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const override;

private:
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	TObjectPtr<UTerRifleEnemyMontageData> MontageData;
	
	UFUNCTION()
	void HandleSniperCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);

	bool IsAimBlockedByWorld(const FVector& Start, const FVector& End, const AActor& Player) const;
	bool TraceLaserLine(const FVector& Start, const FVector& End, FHitResult& OutHit) const;
	void UpdateLaser();
	void DestroyLaser();
	void PickSearchYaw();

	int32 NextMuzzleFlashIndex = 0;
	FVector AimReferenceOffset = FVector::ZeroVector;
	FTransform LastAimFeedbackMuzzle = FTransform::Identity; // 메시 기준 총구, 갱신 안 된 포즈의 반복 누적 방지
	bool bHasAimFeedbackSample = false;
	bool bAimYawHandover = false; // 너무 감겨 짧은 쪽으로 도는 Turn 동안 AO 를 등 뒤 포즈에서 실제 조준 각도로 넘기는 중
	bool bLaserUpdateRequested = false;
	bool bLaserWarningFading = false;
	float SearchTargetYawOffset = 0.f; // 배치 정면 기준 미발견 조준 각도
	double NextSearchPickTime = 0.0;
	double LastFireTime = -1.0e9;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RifleMesh;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> LaserComponent;
};
