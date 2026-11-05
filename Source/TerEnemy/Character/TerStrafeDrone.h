#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "Combat/Damage/TerDamageable.h"
#include "Player/Component/TerLockOnTarget.h"
#include "TerStrafeDrone.generated.h"

class UAIHurtboxComponent;
class UMaterialInstanceDynamic;
class UNiagaraSystem;
class UPointLightComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UTerRandomMuzzleFlashComponent;
class UAbilitySystemComponent;
class ATerStrafeDrone;

DECLARE_MULTICAST_DELEGATE_OneParam(FTerStrafeDroneEvent, ATerStrafeDrone*);

UENUM(BlueprintType)
enum class ETerStrafeDroneState : uint8
{
	/** 풀에 보관 중(숨김·비활성). */
	Inactive,
	/** 모체에서 하늘을 보며 사출되어 솟구쳤다가, 떨어지면서 자세를 잡는 중. */
	Launching,
	/** 대형 위치에서 부유하며 대상을 주시하는 경계 비행. */
	Holding,
	/** 기총소사: 예비 동작 → 곡선 경로로 내려가며 사격 → 최저점을 지나 살짝 올라간다. */
	Strafing,
	/** 선회하며 고도를 회복해 대형으로 돌아가는 중. */
	Recovering,
	/** 피격되어 떨어지고, 바닥에 부딪힌 뒤 구르는 중. */
	Crashing,
	/** 잔해로 멈춤. 잠시 뒤 풀로 돌아간다. */
	Wrecked,
	/** 큰 렌즈의 빨간 조준 원뿔을 좁히며 대상을 추적한다. */
	AimCharging,
	/** 조준 방향을 고정하고 미니건을 짧게 연사한다. */
	AimBurst
};

/**
 * 모체가 소환하는 기총소사 드론. 고정 미니건이라 기체 전체가 바닥의 조준점을 내려다보며 쏜다.
 * 어떤 공격이든 한 번 맞으면 추락해 바닥에서 폭발하고 진행 방향으로 굴러간다.
 * 이동은 물리 없이 직접 계산한다. 시각 메시(DroneMesh/MinigunMesh)와 MuzzleFlash는 BP에 있다.
 */
UCLASS()
class TERENEMY_API ATerStrafeDrone : public APawn, public IAbilitySystemInterface, public ITerDamageable, public ITerLockOnTarget
{
	GENERATED_BODY()

public:
	ATerStrafeDrone();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	virtual FVector GetVelocity() const override { return Velocity; }
	/** 살아서 날고 있는 동안만 락온된다. 추락하면 false가 되어 락온이 풀린다. */
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const override;

	/** 풀에서 꺼내 모체 내부(Start)에서 하늘을 보며 사출한다. Side는 솟구치며 벌어질 수평 방향. */
	void Launch(const FVector& Start, const FVector& Side);

	/** 대기·출격 중 기수를 돌려 주시할 대상. */
	void SetFocusTarget(AActor* Target) { FocusTarget = Target; }

	/** 대형 위치. 모체(분대)가 매 틱 갱신한다. 드론은 이 주변에서 부유한다. */
	void SetHoldPoint(const FVector& Point) { HoldPoint = Point; }

	/** 피해서 돌아가야 할 구(모체). 반지름 0이면 회피하지 않는다. Front 쪽(대상 쪽)으로 비껴간다. */
	void SetAvoidSphere(const FVector& Center, float Radius, const FVector& Front) { AvoidCenter = Center; AvoidRadius = Radius; AvoidFront = Front; }

	/** Holding일 때 기총소사를 시작한다. 교차 공격은 두 드론이 같은 고정 목표 지점을 쓴다. */
	bool BeginStrafe(AActor* Target, const FVector* FixedTargetLocation = nullptr);
	bool BeginAimedAttack(AActor* Target);
	bool IsAimedAttacking() const { return State == ETerStrafeDroneState::AimCharging || State == ETerStrafeDroneState::AimBurst; }

	/** 피격 없이도 즉시 추락시킨다. */
	UFUNCTION(BlueprintCallable, Category="Drone")
	void ForceCrash();

	/**
	 * 모체 파괴로 전원이 끊긴다: LED가 점멸하다 꺼지고 팬이 멈춘다.
	 * 기총소사 중이면 맞은 것처럼 진행 방향으로 날아가 추락하고, 떠 있으면 점멸이 끝난 뒤 제자리에서 떨어진다.
	 */
	UFUNCTION(BlueprintCallable, Category="Drone")
	void PowerDown();

	/** 모체 폭발 속 드론 시체: 즉시 분해되어 InVelocity로 흩어지고 Lifetime 뒤 사라진다. */
	void BlowApart(const FVector& InVelocity, float Lifetime);

	ETerStrafeDroneState GetState() const { return State; }
	bool IsAvailableForStrafe() const { return State == ETerStrafeDroneState::Holding; }
	bool IsAlive() const { return State == ETerStrafeDroneState::Launching || State == ETerStrafeDroneState::Holding
		|| State == ETerStrafeDroneState::Strafing || State == ETerStrafeDroneState::Recovering || IsAimedAttacking(); }
	bool IsInactive() const { return State == ETerStrafeDroneState::Inactive; }

	/** 기총소사가 끝나 공격권을 돌려줄 때. */
	FTerStrafeDroneEvent OnStrafeFinished;
	/** 추락이 시작될 때(분대가 활성 수를 줄인다). */
	FTerStrafeDroneEvent OnDowned;

protected:
	virtual void BeginPlay() override;

	UFUNCTION(BlueprintImplementableEvent, Category="Drone")
	void OnDroneCrashed(FVector ImpactLocation);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone")
	TObjectPtr<USceneComponent> SceneRoot;

	/** 시작 시 DroneMesh 크기에 맞춰 위치·크기를 다시 잡는다(HurtboxScale 배율 적용). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone")
	TObjectPtr<UAIHurtboxComponent> Hurtbox;

	/** 플레이어 피해의 출처(가드 방향 판정이 드론 기준이 된다). 속성은 없다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	/** 큰 렌즈의 조준 연출. 피해 판정은 미니건에서만 발생한다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone|Aimed Attack")
	TObjectPtr<UStaticMeshComponent> AimCone;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone|Aimed Attack")
	TObjectPtr<UStaticMeshComponent> AimDot;

	/** DroneMesh의 body 본 기준, 정면 상단 큰 렌즈 중심. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Aimed Attack")
	FVector AimLensOffset = FVector(0.0, -91.0, -44.5);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Aimed Attack", meta=(ClampMin="0.1", Units="s"))
	float AimChargeTime = 1.5f;

	/** 집속이 끝나 방향을 고정한 뒤 첫 탄을 쏘기까지의 대기. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Aimed Attack", meta=(ClampMin="0", Units="s"))
	float AimedFireDelay = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Aimed Attack", meta=(ClampMin="0.01", Units="s"))
	float AimedBurstDuration = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Aimed Attack", meta=(ClampMin="1", ClampMax="60", Units="deg"))
	float AimConeHalfAngle = 14.0f;

	/** 상태 표시 LED. 경계 중 노랑, 기총소사 예고·사격 중 빨강. 위치·메시·머티리얼은 BP에서 잡는다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone|LED")
	TObjectPtr<UStaticMeshComponent> LedMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone|LED")
	TObjectPtr<UPointLightComponent> LedLight;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|LED")
	FLinearColor AlertLedColor = FLinearColor(1.0f, 0.62f, 0.05f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|LED")
	FLinearColor AttackLedColor = FLinearColor(1.0f, 0.04f, 0.02f);

	/** LED 머티리얼의 색 파라미터 이름. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|LED")
	FName LedColorParameter = TEXT("Color");

	/** LED 머티리얼의 밝기 파라미터 이름(번쩍임에 쓴다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|LED")
	FName LedIntensityParameter = TEXT("Intensity");

	/** 빨강으로 바뀔 때 번쩍이는 시간. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|LED", meta=(Units="s"))
	float LedFlashDuration = 0.25f;

	/** 번쩍이는 순간 평소 밝기에 더하는 배수(LED 발광과 조명 모두). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|LED")
	float LedFlashBoost = 12.0f;

	/** 피격 상자 배율. 메시 크기에서 계산한 기본 상자에 곱한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Damage")
	float HurtboxScale = 1.1f;

	// --------- 출격 ---------
	/** 사출 순간 위로 솟구치는 속도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Launch", meta=(Units="cm/s"))
	float EjectSpeed = 1300.0f;

	/** 사출 순간 옆으로 벌어지는 속도(모체 위로 떨어지지 않게). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Launch", meta=(Units="cm/s"))
	float EjectSideSpeed = 420.0f;

	/** 사출 후 솟구침을 꺾는 중력(cm/s²). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Launch")
	float EjectGravity = 1300.0f;

	/** 사출 순간 기수를 드는 각도(하늘을 본다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Launch", meta=(Units="deg"))
	float EjectPitch = 80.0f;

	// --------- 경계 비행 ---------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Hold", meta=(Units="cm/s"))
	float HoldMaxSpeed = 450.0f;

	/** 대형 위치를 따라가는 반응 속도. 낮을수록 미끄러지듯 따라간다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Hold")
	float HoldResponsiveness = 2.0f;

	/** 대기 중 대형을 따라 움직일 때 진행 방향으로 기울이는 최대 각도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Hold", meta=(Units="deg"))
	float HoldMaxTilt = 14.0f;

	/** 대형 위치 주변에서 부유하며 흔들리는 폭(좌우·앞뒤·상하). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Hold")
	FVector FloatAmplitude = FVector(45.0, 45.0, 30.0);

	/** 부유 흔들림 속도. 1이면 한 주기 약 7~9초. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Hold")
	float FloatSpeed = 1.0f;

	// --------- 기총소사 ---------
	/**
	 * 기총소사 진입 속도. 선회 반경은 그대로 두고 감속·상승·기수 들기를 이 속도에 비례해 빠르게 하므로,
	 * 빨라지면 기총소사 뒤 선회하며 고도를 올리는 동작도 함께 빨라진다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe", meta=(Units="cm/s", ClampMin="100"))
	float StrafeSpeed = 1350.0f;

	/** 공격권을 받으면 LED를 빨갛게 켜고 이 시간 동안 제자리에서 대상을 노려본 뒤 움직이기 시작한다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe", meta=(Units="s"))
	float StrafeTelegraphTime = 0.5f;

	/** 예비 동작: 제자리 대기가 끝난 뒤 앞으로 고꾸라지듯 기수를 숙이는 시간. 이 동작이 끝나야 사격한다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe", meta=(Units="s"))
	float WindUpTime = 0.45f;

	/** 예비 동작에서 숙이는 각도. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe", meta=(Units="deg"))
	float WindUpPitch = 35.0f;

	/** 위에서 볼 때 경로가 휘는 정도: 출발할 때 대상 방향에서 이 각도만큼 바깥(모체 반대쪽)으로 벌어진다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe", meta=(Units="deg", ClampMin="0", ClampMax="80"))
	float StrafeCurveAngle = 35.0f;

	/** 대상을 지나 이만큼 더 나아가며 다시 고도를 올린다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Strafe", meta=(Units="cm"))
	float StrafeOvershoot = 500.0f;

	/** 가장 낮은 지점(대상 위)에서 액터 원점의 지면 위 높이. 기체 메시는 원점보다 약 50~120cm 위에 있다. 캐릭터 공격이 닿는 높이로 둔다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Strafe", meta=(Units="cm"))
	float StrafeBottomHeight = 90.0f;

	/** 대상을 지나 경로 끝까지 다시 올라가는 높이. 이후 선회하며 계속 올라간다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Strafe", meta=(Units="cm"))
	float StrafeExitRise = 120.0f;

	/** 탄착이 대상의 이만큼 앞에서 시작해 대상을 쓸고 지나간다. 사격은 경로 끝까지 이어진다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Strafe", meta=(Units="cm"))
	float StrafeWalkBefore = 600.0f;

	/** 조준점이 기체보다 최소 이만큼 경로상 앞선다(기수가 너무 수직으로 꺾이지 않게). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Strafe", meta=(Units="cm"))
	float StrafeMinAimLead = 600.0f;

	/** 조준을 위해 기수를 숙이는 최대 각도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Strafe", meta=(Units="deg"))
	float StrafeMaxNoseDownPitch = 50.0f;

	/** LED가 빨갛게 켜진 뒤 총열이 다 돌 때까지. 이 시간과 예비 동작이 모두 끝나야 쏜다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Strafe", meta=(Units="s"))
	float SpinUpTime = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Strafe", meta=(Units="s"))
	float SpinDownTime = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Strafe", meta=(Units="s"))
	float FireInterval = 0.07f;

	/** 탄 퍼짐(도). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Strafe", meta=(Units="deg"))
	float FireSpread = 1.5f;

	/** 기총소사 뒤 대형으로 돌아가며 선회하는 반경. 속도가 빠를수록 같은 반경을 더 빨리 돈다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe", meta=(Units="cm"))
	float RecoverTurnRadius = 550.0f;

	/** 선회하며 고도를 올릴 때의 최대 상승각. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe", meta=(Units="deg"))
	float RecoverClimbAngle = 22.0f;

	// --------- 플레이어 피해 ---------
	/** 총알 한 발이 플레이어에게 주는 피해. 약하게. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Damage")
	float BulletDamage = 2.0f;

	/**
	 * 총알 한 발의 Poise 피해. 한 발로는 경직되지 않고, 한 번의 기총소사를 거의 다 맞아야
	 * 플레이어 Poise가 깨져 가벼운 경직이 한 번 들어가는 정도로 둔다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Damage")
	float BulletPoiseDamage = 3.0f;

	/** 총알 판정 반지름. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Damage", meta=(Units="cm"))
	float BulletRadius = 25.0f;

	// --------- 연출 ---------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|FX")
	TObjectPtr<UNiagaraSystem> BulletImpactFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|FX")
	TObjectPtr<UNiagaraSystem> CrashExplosionFX;

	/** 추락 중 중력 배율. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Crash")
	float CrashGravityScale = 1.6f;

	/** 바닥을 구를 때의 감속(cm/s²). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Crash")
	float CrashGroundFriction = 650.0f;

	/** 바닥에 부딪혀 폭발할 때 몸체에서 끊어 떨어뜨릴 본(물리 에셋의 연결 기준). 그 아래 본들이 함께 떨어진다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Crash")
	TArray<FName> BreakOffBones = { TEXT("wing_L"), TEXT("wing_R") };

	/** 끊어진 날개가 옆으로 튕겨 나가는 속도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Crash", meta=(Units="cm/s"))
	float WingEjectSpeed = 650.0f;

	/** 떨어진 미니건이 진행 방향으로 튕겨 나가는 속도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Crash", meta=(Units="cm/s"))
	float GunEjectSpeed = 550.0f;

	/** 폭발로 파편이 위로 솟는 속도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Crash", meta=(Units="cm/s"))
	float DebrisUpSpeed = 450.0f;

	/** 파편 회전 속도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Crash", meta=(Units="deg/s"))
	float DebrisSpin = 540.0f;

	/** 폭발 뒤 진행 방향 관성을 파편에 남기는 비율. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Crash", meta=(ClampMin="0", ClampMax="1"))
	float DebrisCarryMomentum = 0.6f;

	/** 모체 파괴로 전원이 끊길 때 LED가 점멸하는 시간. 떠 있던 드론은 점멸이 끝나면 떨어진다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Crash", meta=(Units="s"))
	float ShutdownBlinkTime = 0.8f;

	/** 점멸 속도(초당 켜짐 횟수). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Crash")
	float ShutdownBlinkRate = 9.0f;

	/** 잔해가 멈춘(분해된) 뒤 사라질 때까지. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Crash", meta=(Units="s"))
	float WreckLifetime = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Mesh")
	FName DroneMeshName = TEXT("DroneMesh");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Mesh")
	FName MinigunMeshName = TEXT("MinigunMesh");

private:
	void SetState(ETerStrafeDroneState NewState);
	void TickLaunch(float DeltaSeconds);
	void TickHold(float DeltaSeconds);
	void TickStrafe(float DeltaSeconds);
	void TickAimedAttack(float DeltaSeconds);
	void UpdateAimVisual(float Alpha);
	void FinishAimedAttack();
	/** 현재 위치에서 대상까지의 기총소사 경로를 만든다. */
	void BuildStrafePath();
	void TickRecover(float DeltaSeconds);
	void TickCrash(float DeltaSeconds);
	void TickBarrel(float DeltaSeconds);
	void FireShot();
	/** MinHorizontalSpeed: 진행 방향으로 이어갈 최소 수평 속도(제자리 낙하는 작게). */
	void StartCrash(const FVector& Push, double MinHorizontalSpeed = 500.0);
	void SetFansRunning(bool bRunning);
	void Deactivate();
	/** 바닥 충돌 폭발: 드론 메시를 물리로 넘기고 날개 연결을 끊어 튕겨내며, 미니건을 떼어 날린다. */
	void BreakApart(const FVector& ImpactPoint);
	/** 풀로 돌아갈 때 분해 전 상태(부착·충돌·물리 연결)로 되돌린다. */
	void RestoreFromBreak();
	void UpdateLed();
	void ApplyLedFlash();
	bool TraceGround(const FVector& From, float Distance, FHitResult& OutHit, const AActor* IgnoredActor = nullptr) const;
	void FaceAlong(const FVector& Direction, float Pitch, float DeltaSeconds, float TurnSpeed);
	/** 주시 대상(없으면 진행 방향)을 보며, 몸체 기준 이동 방향으로 기울인다. */
	void FaceFocus(float DeltaSeconds, float TurnSpeed);
	/** 원하는 수평 이동 방향이 모체를 가로지르면 모체 옆으로 비껴가는 방향으로 바꾼다. */
	FVector AvoidSphere(const FVector& Location, const FVector& Desired, double DestinationDistance) const;
	float GetSpeedScale() const { return StrafeSpeed / 900.0f; }
	/** 기총소사 경로(수평)에서 거리 Distance 지점. 경로 끝을 넘으면 끝 방향으로 연장한다. */
	FVector GetPathPoint(double Distance) const;
	/** 기총소사 경로에서 거리 Distance 지점의 높이. */
	double GetPathHeight(double Distance) const;
	/** 메시 중심(월드). 추락 물리는 이 점으로 계산한다. */
	FVector GetMeshCenter() const;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> CachedDroneMesh;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> CachedMinigunMesh;

	UPROPERTY(Transient)
	TObjectPtr<UTerRandomMuzzleFlashComponent> CachedMuzzleFlash;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LedMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> AimConeMID;

	float LedFlashRemaining = 0.0f;

	// 전원 차단(모체 파괴)
	bool bPoweredDown = false;
	float BlinkRemaining = 0.0f;
	float CurrentWreckLifetime = 4.0f;
	float LedBaseIntensity = 1.0f;
	float LedBaseLight = 0.0f;

	TWeakObjectPtr<AActor> StrafeTarget;
	TWeakObjectPtr<AActor> FocusTarget;
	TWeakObjectPtr<AActor> AimedTarget;
	FVector AimedTargetPoint = FVector::ZeroVector;
	FVector LockedFireDirection = FVector::ForwardVector;
	bool bAimedBurstHit = false;

	UPROPERTY(VisibleInstanceOnly, Category="Drone")
	ETerStrafeDroneState State = ETerStrafeDroneState::Inactive;
	FVector Velocity = FVector::ZeroVector;
	FVector HoldPoint = FVector::ZeroVector;
	FVector AvoidCenter = FVector::ZeroVector;
	float AvoidRadius = 0.0f;
	FVector AvoidFront = FVector::ZeroVector;
	float StateTime = 0.0f;
	/** 부유 흔들림 위상(드론마다 다르게). */
	FVector FloatPhase = FVector::ZeroVector;

	// 기총소사 경로: 수평 점열과 누적 거리. 높이는 거리의 함수로 따로 계산한다.
	TArray<FVector2D> PathPoints;
	TArray<double> PathDistances;
	FVector2D PathEndDir = FVector2D(1.0, 0.0);
	double PathTargetDistance = 0.0;
	double PathTravel = 0.0;
	double PathSpeed = 0.0;
	double PathStartZ = 0.0;
	double PathBottomZ = 0.0;
	double GroundZ = 0.0;
	float NextFireTime = 0.0f;
	bool bFiring = false;
	/** 조준점이 기체보다 경로상 앞선 거리. 예열이 끝나면 고정된다. */
	float AimLead = 0.0f;
	bool bAimLocked = false;
	FVector StrafeDir = FVector::ForwardVector;
	FVector StrafeTargetLocation = FVector::ZeroVector;
	bool bStrafeTargetLocked = false;
	bool bPathBuilt = false;

	// 총열 회전 0~1
	float BarrelSpin = 0.0f;
	float BarrelTarget = 0.0f;

	// 추락: 메시 중심을 기준으로 계산한다(액터 원점은 메시 아래쪽에 있다).
	FVector LocalMeshCenter = FVector::ZeroVector;
	float CrashContactRadius = 30.0f;
	FVector CrashSpinAxis = FVector::RightVector;
	float CrashSpinRate = 0.0f;
	bool bCrashGrounded = false;

	// 분해: 풀 재사용을 위해 분해 전 부착·충돌 상태를 기억해 둔다.
	bool bBrokenApart = false;
	FTransform DroneMeshRelative = FTransform::Identity;
	FTransform MinigunRelative = FTransform::Identity;
	TWeakObjectPtr<USceneComponent> MinigunParent;
	FName MinigunSocket = NAME_None;
	TEnumAsByte<ECollisionChannel> DroneMeshObjectType = ECC_WorldDynamic;
	TEnumAsByte<ECollisionChannel> MinigunObjectType = ECC_WorldDynamic;
	TEnumAsByte<ECollisionEnabled::Type> DroneMeshCollision = ECollisionEnabled::NoCollision;
	TEnumAsByte<ECollisionEnabled::Type> MinigunCollision = ECollisionEnabled::NoCollision;
	FCollisionResponseContainer DroneMeshResponses;
	FCollisionResponseContainer MinigunResponses;
};
