#pragma once

#include "CoreMinimal.h"
#include "TerRifleWalkerCharacter.h"
#include "Curves/CurveFloat.h"
#include "GameplayAbilitySpecHandle.h"
#include "TerAssaultRifleWalkerCharacter.generated.h"

class UTerARSquadSubsystem;
class ATerAssaultRifleWalkerAIController;
class UNiagaraComponent;
class UTerGA_AssaultRifleWalkerAttack;
class UNiagaraSystem;
class UTerRifleEnemyMontageData;
struct FStreamableHandle;

UCLASS()
class TERENEMY_API ATerAssaultRifleWalkerCharacter : public ATerRifleWalkerCharacter {
	GENERATED_BODY()

public:
	ATerAssaultRifleWalkerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual bool OnSquadJoined(ATerCharacter* Player) override;
	virtual bool IsAttackActive() const override;
	virtual void CancelCombatAbilities() override;
	virtual bool StartAttack() override;
	virtual bool CanDodge() const override;
	virtual bool StartDodge() override;
	virtual float GetPlayerLoseDistance() const override { return LoseSightDistance; }
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;

	void UpdateAimOffset(float DeltaTime);
	void InitializeAimReference(const FVector& MuzzleStart, const FVector& MuzzleDirection);
	FRotator GetAimPoseRotation(const FVector& AimPoint, float AimYaw) const;
	FVector GetAimReferenceLocation(float AimYaw) const;
	void UpdateAimFeedback(const FVector& MuzzleStart, const FVector& MuzzleDirection);
	bool GetPlayerAimLocation(FVector& OutLocation) const;
	// 시야 판정 기준점. 높이는 총구, 수평 위치는 몸 중심으로 고정해 조준 자세에 따라 판정이 바뀌지 않게 한다.
	bool GetSightOrigin(FVector& OutLocation) const;
	// 조준 갱신에서 마지막으로 판정한 플레이어 시야 여부(0.1초 주기)
	bool IsAimTargetVisible() const { return bAimTargetVisible; }
	// Location이 플레이어 카메라 방향 기준 전방 범위(FrontHalfAngle) 안인지
	bool IsInPlayerFront(const FVector& Location) const;
	// 전방 선호를 켰으면 이번 목표 위치를 전방에서 고를지 확률로 정한다. 껐으면 값 없음(기존과 같이 동작).
	TOptional<bool> RollFrontPreference(bool bEnabled, float Chance) const;
	
	UAnimMontage* GetFireMontage() const;
	UAnimMontage* GetSitDownMontage() const;
	UAnimMontage* GetStandUpMontage() const;
	
	UTerGA_AssaultRifleWalkerAttack* GetActiveAssaultRifleAttackGA() const;
	bool ShouldPreserveAttackForReaction(const FTerCombatReactionResult& Result) const;
	float GetAccuracyPlayerHealthMultiplier() const;
	UTerARSquadSubsystem* GetARSquadSubsystem();

	// --- 공격 GA 설정 -----------------------------
	/** 연사 탄 수를 설정한 공격 GA 파생 BP. 비워 두면 네이티브 공격 GA를 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Burst")
	TSoftClassPtr<UTerGA_AssaultRifleWalkerAttack> AssaultRifleAttackAbility;
	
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
	
	UPROPERTY(EditDefaultsOnly, Category="Combat|Aim", meta = (ClampMin = "0.0"))
	float DefaultTurnRate = 200.f;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	float AimFeedbackYaw = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	float AimFeedbackPitch = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	float ContinuousAimYaw = 0.f; // 몸 기준으로 보간한 조준 각도

	UPROPERTY(EditDefaultsOnly, Category="Combat")
	float FireRange = 3000.f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "0.01", ClampMax = "0.45", Units = "s"))
	float FireInterval = 0.065f;
	
	// 빗나간 탄이 플레이어 캡슐 윤곽 바깥으로 퍼지는 폭 - 일반 사격
	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "0.0", Units = "cm"))
	float NormalBulletSpreadRadius = 90.f;

	// 빗나간 탄이 플레이어 캡슐 윤곽 바깥으로 퍼지는 폭 - 집중 사격
	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "0.0", Units = "cm"))
	float FocusedBulletSpreadRadius = 40.f;

	// 명중한 탄이 맞는 범위. 조준 뼈 기준 반경
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Bullet", meta = (ClampMin = "0.0", Units = "cm"))
	float HitSpreadRadius = 10.f;

	// 빗나간 탄이 플레이어 캡슐 윤곽에서 최소로 떨어지는 거리
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Bullet", meta = (ClampMin = "0.0", Units = "cm"))
	float MissMargin = 15.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float DodgeCoolTime = 30.f;
	
	// 거리 별 명중률 - near, far
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Bullet")
	FVector2D BulletSpreadDistanceRange = FVector2D(300.0, 1800.0);

	// 거리 별 명중률 배수 - near, far
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Bullet")
	FVector2D AccuracyDistanceMultiplierRange = FVector2D(1.0, 0.5);

	// 플레이어 이동 속도 별 명중률 - near, far
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Bullet")
	FVector2D BulletSpreadPlayerSpeedRange = FVector2D(10.0, 600.0);

	// 플레이어 이동 속도 별 명중률 배수 - slow, fast
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Bullet")
	FVector2D AccuracyPlayerSpeedMultiplierRange = FVector2D(1.0, 0.7);

	// 플레이어 체력 비율(0~1) 별 명중률 배수 커브. 키가 없으면 1
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Bullet")
	FRuntimeFloatCurve AccuracyPlayerHealthMultiplierCurve;
	
	UPROPERTY(EditDefaultsOnly, Category="Combat", meta = (ClampMin = "0.0"))
	float FocusedFireDelay = 1.f;
	
	UPROPERTY(EditDefaultsOnly, Category="Combat", meta = (ClampMin = "0.0"))
	float PerfectFireDelay = 3.f;
	
	UPROPERTY(EditDefaultsOnly, Category="Combat", meta = (ClampMin = "0.0"))
	float MinStrafeDuration = 5.f;
	
	UPROPERTY(EditDefaultsOnly, Category="Combat", meta = (ClampMin = "0.0"))
	float MaxStrafeDuration = 7.f;
	
	UPROPERTY(EditDefaultsOnly, Category="Combat|Positioning", meta = (InlineEditConditionToggle))
	bool bUseAttackMoveFrontChance = false;
	
	// 공격 위치 이동·Strafe 목표를 플레이어 전방에서 고를 확률. 해당 구역에 쓸 후보가 없으면 다른 구역 후보를 쓴다.
	UPROPERTY(EditDefaultsOnly, Category="Combat|Positioning", meta = (EditCondition = "bUseAttackMoveFrontChance", ClampMin = "0.0", ClampMax = "1.0"))
	float AttackMoveFrontChance = 0.5f;
	
	UPROPERTY(EditDefaultsOnly, Category="Combat|Positioning", meta = (InlineEditConditionToggle))
	bool bUseHiddenRepositionFrontChance = false;
	
	// 플레이어가 가려졌을 때 우회 목표를 플레이어 전방에서 고를 확률. 다른 개체와의 분산 점수와 함께 계산한다.
	UPROPERTY(EditDefaultsOnly, Category="Combat|Positioning", meta = (EditCondition = "bUseHiddenRepositionFrontChance", ClampMin = "0.0", ClampMax = "1.0"))
	float HiddenRepositionFrontChance = 0.5f;
	
	// 플레이어 카메라 방향 기준 전방으로 보는 좌우 각도
	UPROPERTY(EditDefaultsOnly, Category="Combat|Positioning", meta = (ClampMin = "0.0", ClampMax = "180.0", Units = "deg"))
	float FrontHalfAngle = 60.f;
	
	bool bEaseAimOnStrafeEntry = false;
	// Strafe 중 시야를 잃어 중단됐을 때 남은 Strafe 시간. 다음 공격에서 이어서 쓴다. 없으면 음수.
	float SavedStrafeRemaining = -1.f;

protected:
	virtual void InitAbilitySystemComponent() override;
	virtual bool ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const override;
	
private:
	// --- 공격 GA 준비 -----------------------------
	void RegisterAssaultRifleAttack(UClass* AttackClass);
	void OnAssaultRifleAttackLoaded(FSoftObjectPath RequestedPath);

	UPROPERTY(EditDefaultsOnly, Category="Animation")
	TObjectPtr<UTerRifleEnemyMontageData> MontageData;
	
	void UpdateCombatAim();
	// 조준 대상 위치. 플레이어가 총구 높이에서 보이면 플레이어, 가려지면 마지막으로 보인 위치를 유지한다.
	bool ResolveAimTargetLocation(FVector& OutLocation);
	ATerAssaultRifleWalkerAIController* GetAssaultRifleWalkerAIController() const;
	
	FTimerHandle CombatAimTimerHandle;
	FGameplayAbilitySpecHandle AssaultRifleAttackHandle;
	TSharedPtr<FStreamableHandle> AssaultRifleAttackLoad;
	bool bHasAimFeedbackSample = false;
	bool bAimReferenceCaptured = false;
	double AimReferenceReadyTime = 0.0;
	double NextAllowedDodgeTime = 0.0;
	FVector AimReferenceOffset = FVector::ZeroVector;
	FVector LastSeenAimLocation = FVector::ZeroVector;
	double NextAimVisibilityCheckTime = 0.0;
	bool bAimTargetVisible = true;
	bool bHasLastSeenAimLocation = false;
	FTransform LastAimFeedbackMuzzle = FTransform::Identity; // 메시 기준 총구, 갱신 안 된 포즈의 반복 누적 방지
	TWeakObjectPtr<UTerARSquadSubsystem> CachedARSquadSubsystem;
};
