// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "TerWalkerCharacter.h"
#include "TerAssaultRifleWalkerCharacter.generated.h"

class UNiagaraComponent;
class UTerGA_AssaultRifleWalkerAttack;
class UNiagaraSystem;
class UTerRifleEnemyMontageData;

UCLASS()
class TERENEMY_API ATerAssaultRifleWalkerCharacter : public ATerWalkerCharacter {
	GENERATED_BODY()

public:
	ATerAssaultRifleWalkerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnSquadEngaged(ATerCharacter* Player) override;
	virtual bool IsAttackActive() const override;
	virtual void CancelCombatAbilities() override;
	virtual bool StartAttack() override;
	virtual bool CanDodge() const override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	
	void UpdateAimOffset();
	void InitializeAimReference(const FVector& MuzzleStart, const FVector& MuzzleDirection);
	FRotator GetAimPoseRotation(const FVector& AimPoint, float AimYaw) const;
	FVector GetAimReferenceLocation(float AimYaw) const;
	void UpdateAimFeedback(const FVector& MuzzleStart, const FVector& MuzzleDirection);
	bool GetPlayerAimLocation(FVector& OutLocation) const;
	bool GetMuzzleRay(FVector& OutStart, FVector& OutDirection) const;
	
	void PlayShotVFX(const FVector& ShotStart, const FVector& ShotEnd, const FVector& ShotDirection);
	void PlayPerfectFireWarningLightVFX();
	void StopPerfectFireWarningLightVFX();
	
	UAnimMontage* GetFireMontage() const;
	UAnimMontage* GetSitDownMontage() const;
	UAnimMontage* GetStandUpMontage() const;
	
	UTerGA_AssaultRifleWalkerAttack* GetActiveAssaultRifleAttackGA() const;
	bool ShouldPreserveAttackForReaction(const FTerCombatReactionResult& Result) const;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TArray<TObjectPtr<UNiagaraSystem>> MuzzleFlashSystems;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TObjectPtr<UNiagaraSystem> BulletVFX;
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	float LoseSightDistance = 1800.f;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	bool bAimOffsetEnabled = false;
	
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Animation")
	bool bStanding = true;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	FRotator AimWorldRotation = FRotator::ZeroRotator; // 고정 사격 기준점과 포즈 보정을 반영한 AO용 월드 방향

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	FVector AimTargetWorldLocation = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "cm"))
	float TargetAimHeightOffset = 5.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim")
	FName TargetAimBone = TEXT("spine_05");

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg"))
	float AimYawCorrection = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg"))
	float AimPitchCorrection = 0.f;

	// 공격 중 하체와 상체 조준 사이 최대 비틀림. AO 뒤쪽 경계(±180)에 닿지 않게 한다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "170.0"))
	float MaxAimTwist = 90.f;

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
	
	// 조준 피치 한도. 근접 회피 등으로 조준 부위가 급격히 낮아져도 총이 바닥을 향하지 않게 한다.
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Aim", meta = (Units = "deg", ClampMin = "0.0", ClampMax = "90.0"))
	float MaxAimPitch = 45.f;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	float AimFeedbackYaw = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	float AimFeedbackPitch = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	float ContinuousAimYaw = 0.f; // 뒤쪽 경계에서도 좌우 분기를 유지하는 몸 기준 조준 각도

	UPROPERTY(EditDefaultsOnly, Category="Combat")
	float FireRange = 3000.f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "0.01", ClampMax = "0.45", Units = "s"))
	float FireInterval = 0.065f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "0.0", Units = "cm"))
	float NormalBulletSpreadRadius = 90.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "0.0", Units = "cm"))
	float FocusedBulletSpreadRadius = 40.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "0.0", Units = "cm"))
	float PerfectBulletSpreadRadius = 2.f;

	// 거리 별 명중률 - near, far
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Bullet Spread")
	FVector2D BulletSpreadDistanceRange = FVector2D(300.0, 1800.0);

	// 거리 별 명중률 가중치 - near, far
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Bullet Spread")
	FVector2D BulletSpreadDistanceMultiplierRange = FVector2D(0.5, 1.5);

	// 플레이어 이동 속도별 명중률 - near, far
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Bullet Spread")
	FVector2D BulletSpreadMovementSpeedRange = FVector2D(10.0, 600.0);

	// 플레이어 이동 속도별 명중률 가중치 - near, far
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Bullet Spread")
	FVector2D BulletSpreadMovementMultiplierRange = FVector2D(1.0, 1.5);
	
	UPROPERTY(EditDefaultsOnly, Category="Combat", meta = (ClampMin = "0.0"))
	float FocusedFireDelay = 3.f;
	
	UPROPERTY(EditDefaultsOnly, Category="Combat", meta = (ClampMin = "0.0"))
	float PerfectFireDelay = 3.f;
	
	UPROPERTY(EditDefaultsOnly, Category="Combat", meta = (ClampMin = "1"))
	int32 NormalFiresPerFocusedFire = 5;
	
	UPROPERTY(EditDefaultsOnly, Category="Combat", meta = (ClampMin = "1"))
	int32 NormalFiresPerPerfectFire = 10;
	
	UPROPERTY(EditDefaultsOnly, Category="Combat", meta = (ClampMin = "0.0"))
	float MinStrafeDuration = 5.f;
	
	UPROPERTY(EditDefaultsOnly, Category="Combat", meta = (ClampMin = "0.0"))
	float MaxStrafeDuration = 7.f;
	
	bool bRetryPerfectFire = false;
	float DefaultTurnRate = 270.f;
	int32 NormalFireCount = 0;
	
protected:
	virtual void InitAbilitySystemComponent() override;
	virtual bool ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const override;
	
private:
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	TObjectPtr<UTerRifleEnemyMontageData> MontageData;
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TObjectPtr<UNiagaraSystem> PerfectFireWarningLightSystem;
	
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> PerfectFireWarningLightComponent;
	
	void UpdateCombatAim();

	FTimerHandle CombatAimTimerHandle;
	bool bHasAimFeedbackSample = false;
	bool bAimReferenceCaptured = false;
	int32 NextMuzzleFlashIndex = 0;
	double AimReferenceReadyTime = 0.0;
	FVector AimReferenceOffset = FVector::ZeroVector;
	FTransform LastAimFeedbackMuzzle = FTransform::Identity; // 메시 기준 총구, 갱신 안 된 포즈의 반복 누적 방지
	
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RifleMesh;
};
