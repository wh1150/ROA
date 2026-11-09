// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "TerWalkerCharacter.h"
#include "TerRifleWalkerCharacter.generated.h"

class UTerGA_RifleWalkerAttack;
class UNiagaraSystem;
UCLASS()
class TERENEMY_API ATerRifleWalkerCharacter : public ATerWalkerCharacter {
	GENERATED_BODY()

public:
	ATerRifleWalkerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	virtual void BeginPlay() override;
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

	FVector GetMuzzleLocation() const;
	bool GetMuzzleRay(FVector& OutStart, FVector& OutDirection) const;
	UAnimMontage* GetFireMontage() const;
	void PlayMuzzleFlash(const FVector& ShotDirection);
	UTerGA_RifleWalkerAttack* GetActiveRifleAttackGA() const;
	bool ShouldPreserveAttackForReaction(const FTerCombatReactionResult& Result) const;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TArray<TObjectPtr<UNiagaraSystem>> MuzzleFlashSystems;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TObjectPtr<UNiagaraSystem> LaserWarningVFX;
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	float LoseSightDistance = 1800.f;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	bool bAimOffsetEnabled = false;
	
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

	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	float AimTurnSpeedDeg = 20.f;
	
	UPROPERTY(EditDefaultsOnly, Category="Combat")
	float FireRange = 3000.f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Rifle Attack", meta = (ClampMin = "0.0", Units = "s"))
	float LaserWarningDuration = 3.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Rifle Attack", meta = (ClampMin = "0.0", Units = "s"))
	float BurstStartDelay = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Rifle Attack", meta = (ClampMin = "0.01", Units = "s"))
	float ShotInterval = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Rifle Attack", meta = (ClampMin = "1"))
	int32 ShotsPerBurst = 3;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Rifle Attack", meta = (ClampMin = "1"))
	int32 BurstCount = 5;
	
	float DefaultTurnRate = 270.f;
	
protected:
	virtual void InitAbilitySystemComponent() override;
	virtual bool ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const override;
	
private:
	int32 NextMuzzleFlashIndex = 0;
	FVector AimReferenceOffset = FVector::ZeroVector;
	FTransform LastAimFeedbackMuzzle = FTransform::Identity; // 메시 기준 총구, 갱신 안 된 포즈의 반복 누적 방지
	bool bHasAimFeedbackSample = false;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RifleMesh;
};
