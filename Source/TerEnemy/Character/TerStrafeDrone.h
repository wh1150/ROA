#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "Combat/Damage/TerDamageable.h"
#include "Combat/Ride/TerRideable.h"
#include "Interaction/TerInteractable.h"
#include "Player/Component/TerLockOnTarget.h"
#include "Common/TerDroneCorpseDissolve.h"
#include "Combat/Damage/TerDroneParryChain.h"
#include "World/Spawn/TerSelfDrivenEnemy.h"
#include "TerStrafeDrone.generated.h"

class UAIHurtboxComponent;
class UAnimMontage;
class UBoxComponent;
class UCurveFloat;
class UInstancedStaticMeshComponent;
class UTerCameraMode;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UTerRandomMuzzleFlashComponent;
class UAbilitySystemComponent;
class ATerStrafeDrone;
class ATerDroneCarrierSphere;
class UTerDroneStandaloneComponent;
class UTerSoundCatalogComponent;
class UAudioComponent;
class USoundBase;
class UTerScannableComponent;
class UPrimitiveComponent;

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
	AimBurst,
	/** 플레이어가 올라탔다: 당황해서 고도를 올리며 흔들린다. 머리에 검이 꽂히기 전까지. */
	Startled,
	/** 검이 꽂혀 동력을 잃고 천천히 하강하며 무차별로 미니건을 쏜다. 바닥에 닿거나 던져지면 끝난다. */
	Ridden,
	/** 탑승자가 조준 방향으로 던졌다: 직선으로 날아가 적이나 지형에 부딪히거나 사거리 끝에서 폭발한다. */
	Thrown,
	/** 공격을 중지하고 모체 위로 접근한 뒤 해치 안으로 돌아간다. */
	Returning
};

/**
 * 모체가 소환하는 기총소사 드론. 고정 미니건이라 기체 전체가 바닥의 조준점을 내려다보며 쏜다.
 * 어떤 공격이든 한 번 맞으면 추락해 바닥에서 폭발하고 진행 방향으로 굴러간다.
 * 이동은 물리 없이 직접 계산한다. 시각 메시(DroneMesh/MinigunMesh)와 MuzzleFlash는 BP에 있다.
 */
UCLASS()
class TERENEMY_API ATerStrafeDrone : public APawn, public IAbilitySystemInterface, public ITerDamageable,
	public ITerLockOnTarget, public ITerRideable, public ITerInteractable, public ITerSelfDrivenEnemy
{
	GENERATED_BODY()

public:
	ATerStrafeDrone();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;

	// ITerRideable
	/** 기총소사 중이고 지면에서 RideableHeight 이내일 때만 올라탈 수 있다. */
	virtual bool CanBeRidden(const AActor* Rider) const override;
	virtual bool BeginRide(AActor* Rider) override;
	virtual void NotifyRiderMounted() override;
	virtual void BeginThrowWindup() override;
	/** 레이저가 모체의 벗겨진 장갑(노출부)에 닿아 있으면 그 지점을 막타 목표로 확정한다. */
	virtual bool LockRideFinisher(const FVector& AimPoint) override;
	virtual void NotifySwordPlanted(const FVector& SwordGripLocation) override;
	virtual void EndRide(ETerRideEndReason Reason) override;
	virtual FTerRideEndedDelegate& GetOnRideEnded() override { return OnRideEnded; }
	virtual USceneComponent* GetRideAnchor(FName& OutSocket, FTransform& OutRelative) const override;
	virtual TSubclassOf<UTerGameplayAbility_RideDrone> GetRideAbilityClass() const override { return RideAbilityClass; }
	virtual UAnimMontage* GetRideMountMontage() const override { return RideMountMontage; }
	virtual UAnimMontage* GetRideThrowMontage() const override { return RideThrowMontage; }
	virtual TSubclassOf<UTerCameraMode> GetRideCameraMode() const override { return RideCameraMode; }
	virtual const UCurveFloat* GetRideMountTimeDilationCurve() const override { return RideMountTimeDilation; }
	virtual const UCurveFloat* GetRideThrowTimeDilationCurve() const override { return RideThrowTimeDilation; }
	virtual void SetRideAim(const FRotator& AimRotation) override { RideAim = AimRotation; bRideAimValid = true; }
	virtual void SetRideFallSteer(const FVector& WorldDirection) override { RideFallSteer = WorldDirection.GetSafeNormal2D(); }
	/** 미니건이 지금 실제로 향한 방향. 탑승자의 카메라가 이 방향을 따라 본다. */
	virtual FRotator GetRideLookRotation() const override;
	virtual bool TryGetRideAimPoint(FVector& OutPoint) const override;
	/** 동력을 잃어 조종 가능한 상태(Ridden)일 때만 던질 수 있다. */
	virtual bool CanBeThrown() const override { return bRideActive && !bEndingRide && State == ETerStrafeDroneState::Ridden; }
	virtual bool ThrowFromRide(const FVector& Direction) override;
	bool IsRidden() const { return State == ETerStrafeDroneState::Startled || State == ETerStrafeDroneState::Ridden; }

	// ITerInteractable: 기총소사로 내려온 그 순간에만 "올라타기"를 받는다(CanBeRidden과 같은 조건).
	/** 접근 이동은 생략한다. 공중·락온·컨트롤러 회전 중에는 즉시 실행하고, 그 외에는 최대 0.3초 방향을 맞춘다. */
	virtual bool CanInteract_Implementation(const ATerCharacter* Interactor) const override;
	virtual void GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const override;
	virtual bool ExecuteInteractionOption_Implementation(ATerCharacter* Interactor, const FTerInteractionOption& Option) override;
	virtual FVector GetVelocity() const override { return Velocity; }
	/** 살아서 날고 있는 동안만 락온된다. 추락하면 false가 되어 락온이 풀린다. */
	virtual FVector GetDefaultLockOnPivotLocation() const override;
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const override;

	/** 풀에서 꺼내 모체 내부(Start)에서 하늘을 보며 사출한다. Side는 솟구치며 벌어질 수평 방향. */
	void Launch(const FVector& Start, const FVector& Side);
	void ReturnToCarrier(const FVector& Entry, const FVector& Hatch);

	/** 대기·출격 중 기수를 돌려 주시할 대상. */
	void SetFocusTarget(AActor* Target) { FocusTarget = Target; }

	/** 대형 위치. 모체(분대)가 매 틱 갱신한다. 드론은 이 주변에서 부유한다. */
	void SetHoldPoint(const FVector& Point, const FVector& TargetVelocity = FVector::ZeroVector) { HoldPoint = Point; HoldVelocity = TargetVelocity; }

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
	float GetCorpseDissolveEndDelay() const;

	ETerStrafeDroneState GetState() const { return State; }
	bool IsAvailableForStrafe() const { return State == ETerStrafeDroneState::Holding; }
	FVector GetAttackOrigin() const;
	bool IsAlive() const { return State == ETerStrafeDroneState::Launching || State == ETerStrafeDroneState::Holding
		|| State == ETerStrafeDroneState::Strafing || State == ETerStrafeDroneState::Recovering || State == ETerStrafeDroneState::Returning || IsAimedAttacking(); }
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

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Scan")
	TObjectPtr<UTerScannableComponent> ScannableComponent;

	/** 플레이어 피해의 출처(가드 방향 판정이 드론 기준이 된다). 속성은 없다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone")
	TObjectPtr<UTerSoundCatalogComponent> SoundCatalogComponent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="0"))
	float KillNuxReward = 0.0f;

	/** 탑승자가 붙는 위치. 드론 기준 앞이 +X, 위가 +Z다. 캐릭터 캡슐 중심이 놓이므로 BP에서 발이 기체 위에 오도록 옮긴다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone|Ride")
	TObjectPtr<USceneComponent> RideAnchor;

	/** 플레이어 상호작용 탐색(Interactable 오브젝트 타입 오버랩)에 걸리는 범위. 기체와 함께 움직인다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone|Ride")
	TObjectPtr<UBoxComponent> InteractionBounds;

	/** 큰 렌즈의 조준 연출. 피해 판정은 미니건에서만 발생한다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone|Aimed Attack")
	TObjectPtr<UStaticMeshComponent> AimCone;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone|Aimed Attack")
	TObjectPtr<UStaticMeshComponent> AimDot;

	/** 조준 중 렌즈에서 무작위 방향으로 짧게 발사되는 레이저 풀. 피해 판정은 없다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone|Aimed Attack")
	TObjectPtr<UInstancedStaticMeshComponent> AimScan;

	/** 레벨에 직접 배치했을 때(모체 분대 없이)의 순찰·감지·공격. 분대가 내보낸 드론에서는 켜지지 않는다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone|Standalone")
	TObjectPtr<UTerDroneStandaloneComponent> Standalone;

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
	float HoldMaxSpeed = 1200.0f;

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

	/** 기총소사 예고가 시작될 때 렌즈에서 한 번 번쩍이는 섬광. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Drone|Strafe")
	TObjectPtr<UNiagaraComponent> StrafeWarning;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Strafe")
	TObjectPtr<UNiagaraSystem> StrafeWarningFX;

	/** 예고 대기보다 길게 재생하지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Strafe", meta=(Units="s", ClampMin="0"))
	float StrafeWarningDuration = 0.4f;

	/** 예비 동작: 제자리 대기가 끝난 뒤 앞으로 고꾸라지듯 기수를 숙이는 시간. 이 동작이 끝나야 사격한다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe", meta=(Units="s"))
	float WindUpTime = 0.45f;

	/** 예비 동작에서 숙이는 각도. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe", meta=(Units="deg"))
	float WindUpPitch = 35.0f;

	/** 위에서 볼 때 경로가 휘는 정도: 출발할 때 대상 방향에서 이 각도만큼 바깥(모체 반대쪽)으로 벌어진다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe", meta=(Units="deg", ClampMin="0", ClampMax="80"))
	float StrafeCurveAngle = 35.0f;

	/** 현재 경로 속도로 탄착이 최초 목표 지점에 도달하기 몇 초 전부터 유도할지. 진입·예비 동작에는 적용하지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe|Tracking", meta=(Units="s", ClampMin="0"))
	float StrafeTrackingStartLeadTime = 0.4f;

	/** 보정 시작 뒤 최대 강도까지 부드럽게 높이는 시간. 0이면 바로 최대 강도. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe|Tracking", meta=(Units="s", ClampMin="0"))
	float StrafeTrackingRampDuration = 0.2f;

	/** 원래 곡선 비행에 더할 수 있는 최대 기수 각도. 경로를 옆으로 평행 이동시키지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe|Tracking", meta=(Units="deg", ClampMin="0", ClampMax="60"))
	float StrafeTrackingMaxAngle = 18.0f;

	/** 최대 보정 속도. 원래 선회가 직선으로 펴지거나 반전되지 않도록 곡률 제한도 함께 적용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Strafe|Tracking", meta=(Units="deg/s", ClampMin="0"))
	float StrafeTrackingTurnRate = 60.0f;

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
	/** 기총소사·조준사격이 플레이어에게 주는 피해. 공격 한 번에 한 발만 피해가 들어간다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Damage")
	float BulletDamage = 20.0f;

	/**
	 * 총알 한 발의 Poise 피해. 한 발로는 경직되지 않고, 한 번의 기총소사를 거의 다 맞아야
	 * 플레이어 Poise가 깨져 가벼운 경직이 한 번 들어가는 정도로 둔다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Damage")
	float BulletPoiseDamage = 3.0f;

	/** 총알 판정 반지름. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Damage", meta=(Units="cm"))
	float BulletRadius = 25.0f;

	// --------- 탑승 ---------
	/** 기총소사 중 지면에서 이 높이 이내로 내려왔을 때만 올라탈 수 있다(상호작용 프롬프트가 뜬다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="cm", ClampMin="0"))
	float RideableHeight = 450.0f;

	/** 상호작용 프롬프트 문구. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride")
	FText RidePromptText = NSLOCTEXT("TerEnemy", "StrafeDroneRide", "Ride");

	/** 플레이어에게 일회성으로 부여할 탑승 어빌리티. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Drone|Ride")
	TSubclassOf<UTerGameplayAbility_RideDrone> RideAbilityClass;

	/** 올라탈 때 탑승자가 재생할 몽타주. 비워 두면 포물선 이동만 한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride")
	TObjectPtr<UAnimMontage> RideMountMontage;

	/** 던질 때 탑승자가 재생할 몽타주(뛰어내리며 검을 휘두름). 드론을 놓는 순간 Ter.Player.Event.Ride.ThrowRelease 이벤트를 보내면 그때 던지고, 없으면 어빌리티의 ThrowReleaseDelay 뒤에 던진다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride")
	TObjectPtr<UAnimMontage> RideThrowMontage;

	/** 올라타기·차기 연출 카메라 모드(UTerCameraMode_RideShot 블루프린트). 비워 두면 연출 카메라를 쓰지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride")
	TSubclassOf<UTerCameraMode> RideCameraMode;

	/** 올라타는 동안 전역 시간 배율. 가로축 = 올라타기 몽타주 시간(초), 세로축 = 배율(1 = 보통). 착지할 때까지 적용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride")
	TObjectPtr<UCurveFloat> RideMountTimeDilation;

	/** 차기 전역 시간 배율. 가로축 = 차기 시작 후 게임 시간(초), 세로축 = 배율. 타격 후 2초까지 적용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride")
	TObjectPtr<UCurveFloat> RideThrowTimeDilation;

	/** 탑승자 위치(RideAnchor 기준) 추가 보정. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride")
	FTransform RideRiderRelative = FTransform::Identity;

	/**
	 * 모체(분대의 회피 구)가 없을 때 당황해서 올라가는 높이. 모체가 있으면 구체의 천장(회피 구의 꼭대기)까지 올라간다.
	 * 선회·감속은 기존 기총소사 뒤 복귀(Recovering)와 같고, 대형으로 돌아가지는 않는다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="cm", ClampMin="0"))
	float StartledRiseHeight = 600.0f;

	/** 당황한 상승의 최대 속도. 탑승자가 이 상승을 따라 뛰어오르므로 너무 빠르면 점프가 비정상적으로 높아진다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="cm/s", ClampMin="1"))
	float StartledClimbSpeed = 350.0f;

	/** 탑승자가 올라탄 뒤(검이 꽂히기 전) 당황한 상승의 최대 속도. 올라타는 동안보다 조금 더 높인다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="cm/s", ClampMin="1"))
	float StartledMountedClimbSpeed = 450.0f;

	/** 당황한 상승이 최대 속도에 다가가는 정도(작을수록 처음에 완만하게 오른다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(ClampMin="0"))
	float StartledClimbInterpSpeed = 1.5f;

	/** 검이 꽂혀 동력을 잃을 때 수평 속도를 얼마나 유지하는지(1이면 그대로 미끄러진다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(ClampMin="0", ClampMax="1"))
	float RideMomentumKeep = 0.7f;

	/** 중심을 잃고 옆으로 휘어 떨어지는 선회 속도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="deg/s", ClampMin="0"))
	float RideDriftTurnRate = 30.0f;

	/** 탑승자가 WASD로 고른 추락 방향으로 진행 방향이 돌아가는 속도. 입력이 없으면 원래대로 옆으로 휘어 떨어진다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="deg/s", ClampMin="0"))
	float RideFallSteerTurnRate = 90.0f;

	/** 추락하며 수평 속도가 서서히 줄어 이 속도에 가까워진다(0이면 멈출 때까지). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="cm/s", ClampMin="0"))
	float RideDriftMinSpeed = 150.0f;

	/** 수평 속도가 줄어드는 정도(클수록 빨리 느려진다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(ClampMin="0"))
	float RideDriftSlowdown = 0.5f;

	/** 검이 꽂히지 않아도 이 시간이 지나면 동력을 잃는다(안전장치). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="s", ClampMin="0.1"))
	float StartledMaxTime = 2.5f;

	/** 동력을 잃은 뒤 하강 속도. 낮을수록 오래 조종할 수 있다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="cm/s", ClampMin="1"))
	float RideDescentSpeed = 117.0f;

	/**
	 * 액터 원점이 지면에서 이 높이 이내로 내려오면 바닥에 닿은 것으로 보고, 그 자리에서 터지며 탑승자를 내려준다.
	 * 던진 드론이 출발하자마자 바닥에 걸리지 않도록 실제로는 ThrowHitRadius + 20보다 낮아지지 않는다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="cm", ClampMin="0"))
	float RideGroundClearance = 25.0f;

	/** 탑승 시간 상한(바닥을 못 찾는 경우의 안전장치). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="s", ClampMin="1"))
	float RideMaxTime = 15.0f;

	/** 동력을 잃은 뒤 기수를 내리는 각도(사선 사격). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="deg"))
	float RideNoseDownPitch = 35.0f;

	/** 무차별 사격의 탄 퍼짐. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="deg", ClampMin="0"))
	float RideFireSpread = 10.0f;

	/**
	 * 불안정한 기체의 흔들림: 목표 조준(마우스)에서 기체가 제멋대로 벗어나는 무작위 각가속(도/초/√초).
	 * 카메라가 드론의 실제 방향을 따라 보므로 클수록 화면이 크게 휘청거린다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride|Sway", meta=(Units="deg/s", ClampMin="0"))
	float RideSwayStrength = 80.0f;

	/** 흔들림 속도가 줄어드는 정도. 작을수록 한 방향으로 오래 휩쓸린다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride|Sway", meta=(ClampMin="0.1"))
	float RideSwayDamping = 2.0f;

	/** 목표 조준으로 되돌아가려는 복원력. 클수록 목표 근처에서 떨고, 작을수록 크게 벗어난다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride|Sway", meta=(ClampMin="0"))
	float RideSwayStiffness = 16.0f;

	/** 이따금 기체가 확 쏠리는 충격의 세기(도/초). 0이면 없다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride|Sway", meta=(Units="deg/s", ClampMin="0"))
	float RideKickStrength = 70.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride|Sway", meta=(Units="s", ClampMin="0.1"))
	float RideKickIntervalMin = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride|Sway", meta=(Units="s", ClampMin="0.1"))
	float RideKickIntervalMax = 0.9f;

	/** 잔떨림 폭(도). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride|Sway", meta=(Units="deg", ClampMin="0"))
	float RideJitterDegrees = 0.9f;

	/**
	 * 마우스를 가만히 둬도 기체가 계속 크게 휘청이는 느리고 큰 흔들림의 폭(도).
	 * 무작위 흔들림과 별개로 항상 더해져 화면이 한 곳에 머물지 못한다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride|Sway", meta=(Units="deg", ClampMin="0"))
	float RideWanderDegrees = 4.0f;

	/** 큰 흔들림이 바뀌는 속도(클수록 빠르게 휘청인다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride|Sway", meta=(ClampMin="0.05"))
	float RideWanderSpeed = 2.2f;

	/** 조종 중 마우스 조준 방향으로 기수가 따라 도는 속도. 클수록 흔들림이 날카롭게 화면에 전달된다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(ClampMin="0.1"))
	float RideAimTurnSpeed = 20.0f;

	/** 조준 상하 한계(도). 너무 위나 아래로 꺾이지 않게. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="deg"))
	float RideAimMinPitch = -80.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride", meta=(Units="deg"))
	float RideAimMaxPitch = 30.0f;

	// --------- 던지기 ---------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Throw", meta=(Units="cm/s", ClampMin="1"))
	float ThrowSpeed = 3200.0f;

	/** 이만큼 날아가도 아무것도 안 맞으면 그 자리에서 폭발한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Throw", meta=(Units="cm", ClampMin="1"))
	float ThrowRange = 3500.0f;

	/** 날아가는 동안의 충돌 판정 반지름. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Throw", meta=(Units="cm", ClampMin="1"))
	float ThrowHitRadius = 90.0f;

	/** 날아가며 앞축으로 도는 속도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Throw", meta=(Units="deg/s"))
	float ThrowSpinRate = 720.0f;

	/** 폭발이 피해를 주는 반경(구체·다른 드론·적). 탑승자와 플레이어는 제외. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Throw", meta=(Units="cm", ClampMin="1"))
	float ThrowExplosionRadius = 500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Throw")
	float ThrowExplosionDamage = 3000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Throw")
	float ThrowExplosionPoiseDamage = 40.0f;

	/** 던진 드론 폭발 FX. 비워 두면 추락 폭발 FX를 쓴다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Throw")
	TObjectPtr<UNiagaraSystem> ThrowExplosionFX;

	/** 던진 드론이 터질 때. */
	UPROPERTY(EditDefaultsOnly, Category="Drone|Throw")
	TObjectPtr<USoundBase> ThrowExplosionSound;

	/** 미니건 한 발마다 총구에서 하나를 무작위로 재생한다(기총소사·조준사격·탑승 사격 공통). */
	UPROPERTY(EditDefaultsOnly, Category="Drone|Sound")
	TArray<TObjectPtr<USoundBase>> ShotSounds;

	/** 팬이 도는 동안 기체에 붙어 반복한다. */
	UPROPERTY(EditDefaultsOnly, Category="Drone|Sound")
	TObjectPtr<USoundBase> FlightLoopSound;

	/** 탑승 중 총알이 적에게 주는 피해. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride")
	float RideBulletDamage = 18.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride")
	float RideBulletPoiseDamage = 4.0f;

	// --------- 연출 ---------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|FX")
	TObjectPtr<UNiagaraSystem> BulletImpactFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|FX")
	TObjectPtr<UNiagaraSystem> BulletTrailFX;

	/** SM_GunShells_SMG를 사용하는 단발 탄피 배출 시스템. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|FX")
	TObjectPtr<UNiagaraSystem> ShellEjectionFX;

	/** 미니건 메시 로컬 좌표의 약실 옆 배출 위치. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|FX", meta=(Units="cm"))
	FVector ShellEjectionOffset = FVector(18.0, 35.0, -20.0);

	/** 탑승 중 총알이 드론·적의 표면에 맞았을 때의 탄착 FX. 비워 두면 BulletImpactFX를 쓴다. 구체 표면은 항상 BulletImpactFX를 쓴다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|FX")
	TObjectPtr<UNiagaraSystem> RideHitImpactFX;

	/** 맞은 표면에서 함께 튀는 미세한 스파크 파티클. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|FX")
	TObjectPtr<UNiagaraSystem> RideHitSparkFX;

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
	float WreckLifetime = 2.5f;

	/** 시체 수명의 마지막에 디졸브할 시간. 0이면 즉시 숨긴다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Death", meta=(Units="s", ClampMin="0"))
	float CorpseDissolveDuration = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drone|Death")
	TObjectPtr<UMaterialInterface> CorpseDissolveMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Mesh")
	FName DroneMeshName = TEXT("DroneMesh");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Mesh")
	FName MinigunMeshName = TEXT("MinigunMesh");

private:
	friend class FTerDroneCarrierReengagementTest;
	void TickReturn(float DeltaSeconds);
	FVector ReturnHatch = FVector::ZeroVector;
	bool bReturnEntering = false;
	friend class UTerGameFeatureAction_PreloadDroneAssets;
	friend class FTerDroneCarrierAvoidanceTest;
	FVector ConstrainFormationStep(const FVector& Start, const FVector& End) const;
	friend class FTerDroneCorpseDissolveTest;
	friend class FTerDroneSquadTest;
	double WreckStartTime = 0.0;
	UPROPERTY(EditAnywhere, Category="Drone|Death")
	FTerDroneCorpseDissolve CorpseDissolve;
	void SetState(ETerStrafeDroneState NewState);
	void TickLaunch(float DeltaSeconds);
	void TickHold(float DeltaSeconds);
	void TickStrafe(float DeltaSeconds);
	double UpdateStrafeTracking(float DeltaSeconds);
	void TickAimedAttack(float DeltaSeconds);
	void UpdateAimVisual(float Alpha);
	void InitializeAimScan();
	void UpdateAimScan(const FVector& Origin, const FVector& Direction, float HalfAngleRadians);
	void FinishAimedAttack();
	/** 현재 위치에서 대상까지의 기총소사 경로를 만든다. */
	void BuildStrafePath();
	void TickRecover(float DeltaSeconds);
	void TickCrash(float DeltaSeconds);
	void TickBarrel(float DeltaSeconds);
	void FireShot();
	/** 일반 사격·탑승 사격에서 공통으로 쓰는 총구 섬광, 탄 궤적, 탄피 배출. */
	void PlayShotFX(const FVector& Start, const FVector& End);
	void MoveDuringRide(FVector Delta, const FRotator& Rotation);
	void TickStartled(float DeltaSeconds);
	void TickRidden(float DeltaSeconds);
	void EnterRidden();
	void PlaySwordImpact(UNiagaraSystem* System);
	void PlaySwordSpark();
	void TickThrown(float DeltaSeconds);
	void EnterThrown();
	/** 던진 드론의 폭발: 반경 안의 구체·다른 드론·적에게 피해를 주고 분해된다. */
	/** CarrierImpact: 모체 표면에 직접 닿은 지점. bCoreImpact면 드러난 코어, 아니면 장갑이다. */
	void Explode(const FVector& Location, const FHitResult* CarrierImpact = nullptr, bool bCoreImpact = false);
	/** 조종 중 미니건이 향한 방향으로 빨간 레이저를 보인다. */
	void UpdateRideLaser();
	/**
	 * Start→End 선분을 따라 탑승 사격이 맞히는 가장 가까운 피격 대상을 찾는다(탑승자·자기 자신 제외, 모체는 포함).
	 * 지형 트레이스는 구체·드론을 통과하므로, 피격 상자에 내접하는 타원체 표면을 맞힌 점으로 본다.
	 */
	bool FindRideShotVictim(const FVector& Start, const FVector& End, const FVector& Dir, AActor*& OutVictim,
		FHitResult& OutHit, FVector& OutPoint, FVector& OutNormal) const;
	/** 한 번 터지는 FX를 스폰한다. 반복(루프)하는 시스템이어도 Duration 뒤 방출을 멈춰 공중에 남지 않는다. */
	void SpawnTimedFX(UNiagaraSystem* System, const FVector& Location, const FRotator& Rotation, float Duration) const;
	/** 탑승 중 무차별 사격 한 발. 탑승자와 자기 자신을 뺀 모든 피격 대상에 피해를 준다. */
	void FireRideShot();
	/** OnDowned를 드론당 한 번만 방송한다. */
	void BroadcastDownedOnce();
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

	static constexpr int32 AimScanRayCount = 8;
	struct FAimScanRay
	{
		FVector Direction = FVector::ZeroVector;
		float ExpiresAt = -1.0f;
		float Brightness = 0.0f;
	};
	FAimScanRay AimScanRays[AimScanRayCount];
	int32 NextAimScanRay = 0;
	friend class FTerDroneAimScanTest;

	float LedFlashRemaining = 0.0f;

	// 탑승
	FTerRideEndedDelegate OnRideEnded;
	TWeakObjectPtr<AActor> RideRider;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride|FX", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UNiagaraSystem> SwordPlantFX;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone|Ride|FX", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UNiagaraSystem> SwordSparkFX;
	FTimerHandle SwordSparkTimer;
	FName SwordImpactBone;
	/** 검이 닿은 표면 위치와 법선. 드론 몸통 본 기준으로 보관한다. */
	FVector SwordImpactLocation = FVector::ZeroVector;
	FRotator SwordImpactRotation = FRotator::ZeroRotator;
	bool bRideActive = false;
	/** 이번 탑승에서 탑승자가 올라타기를 마치고 붙었는지(당황한 상승 속도를 고른다). */
	bool bRiderMounted = false;
	/** 탑승자가 차기를 시작해 날아가기를 기다리는 중(제자리에서 흔들리기만 한다). */
	bool bThrowWindup = false;
	bool bEndingRide = false;
	/** 추락·탑승으로 OnDowned를 이미 방송했는지(분대 활성 수가 두 번 줄지 않게). Launch/Deactivate에서 초기화. */
	bool bDownedBroadcast = false;
	double RideStartZ = 0.0;
	double RideBaseYaw = 0.0;
	/** 탑승 중 수평 진행 방향(단위 벡터)과 속도. 탑승 직전의 관성을 이어받는다. */
	FVector RideHeading = FVector::ForwardVector;
	double RideHorizontalSpeed = 0.0;
	/** 동력을 잃은 뒤 휘어 떨어지는 방향(+1/-1). */
	float RideDriftSign = 1.0f;
	/** 탑승자가 WASD로 고른 추락 방향(월드 수평 단위 벡터, 입력이 없으면 0). */
	FVector RideFallSteer = FVector::ZeroVector;
	/** 조종이 시작된 뒤 목표 고도(GetRideCeilingZ)에 올라 하강을 시작했는가. */
	bool bRideSettled = false;
	/** 바닥에 닿아 탑승이 끝날 때 터질 지면 지점. */
	FVector RideGroundPoint = FVector::ZeroVector;
	/** 올라탄 뒤 오르는 목표 고도이자 조종(하강)을 시작하는 고도: 모체의 천장, 없으면 탑승 시작 고도 + StartledRiseHeight. */
	double GetRideCeilingZ() const;
	/** 지면 지점에서 추락 폭발을 일으킨다. 그 자리에서 분해되면 true. */
	bool CrashAt(const FVector& GroundPoint);
	/** 탑승자가 마우스로 움직이는 목표 조준. 어빌리티가 매 틱 갱신한다. 기체는 여기서 흔들리며 벗어난다. */
	FRotator RideAim = FRotator::ZeroRotator;
	friend class FTerDroneThrowAimTest;
	FVector RideLaserPoint = FVector::ZeroVector;
	bool bRideLaserValid = false;
	bool bRideLaserHit = false;
	bool bRideAimValid = false;
	/** 목표 조준에서 벗어난 흔들림(도: X=좌우, Y=상하)과 그 속도. */
	FVector2D RideSwayOffset = FVector2D::ZeroVector;
	FVector2D RideSwayVelocity = FVector2D::ZeroVector;
	double RideNextKickTime = 0.0;
	float RideNoiseSeed = 0.0f;
	// 던지기
	FVector PendingThrowDir = FVector::ForwardVector;
	FVector ThrowDirection = FVector::ForwardVector;
	double ThrowTravelled = 0.0;
	/** 던진 탑승자: 폭발·충돌 판정에서 제외하고 피해의 출처로 쓴다. */
	TWeakObjectPtr<AActor> ThrowRider;
	/** 차기 순간 확정한 막타 목표: 모체와 노출부 표면의 지점(FinisherSurface 기준). 날아가는 동안 이 지점을 따라가 반드시 노출부 폭발로 끝난다. */
	TWeakObjectPtr<ATerDroneCarrierSphere> FinisherCarrier;
	TWeakObjectPtr<UPrimitiveComponent> FinisherSurface;
	FVector FinisherLocalPoint = FVector::ZeroVector;
	friend class FTerDroneRideFinisherTest;
	friend class FTerDroneRideFallSteerTest;
	friend class FTerDroneRideAltitudeTest;
	friend class FTerDroneStandaloneTest;
	friend class FTerDroneGroupTest;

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
	/** 기총소사/조준 사격 한 번의 플레이어 판정 예산. 다음 사격을 시작할 때 초기화한다. */
	struct FPlayerBulletHitState
	{
		FTerDroneParryAttackState ParryAttack;
		int32 ContactCount = 0;
		int32 ContactLimit = 5;
		int32 PerfectGuardCount = 0;
		bool bHit = false;
		bool CanHit() const { return ContactCount < ContactLimit && PerfectGuardCount < 3 && !bHit; }
		void RecordResolution(const FTerDamageResolution& Resolution);
	};
	FPlayerBulletHitState PlayerBulletHits;
	friend class FTerDroneBulletHitBudgetTest;
	friend class FTerDroneCarrierWeakPointTest;

	UPROPERTY(VisibleInstanceOnly, Category="Drone")
	ETerStrafeDroneState State = ETerStrafeDroneState::Inactive;
	FVector Velocity = FVector::ZeroVector;
	FVector HoldPoint = FVector::ZeroVector;
	FVector HoldVelocity = FVector::ZeroVector;
	FVector SmoothedHoldVelocity = FVector::ZeroVector;
	/** Individual response stays stable across formation changes and pool reuse. */
	float HoldResponseScale = 1.0f;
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
	friend class FTerDroneStrafeTrackingTest;
	FVector StrafeTrackingOrigin = FVector::ZeroVector;
	double StrafeTrackingYaw = 0.0;
	FVector StrafeTrackingDisplacement = FVector::ZeroVector;
	bool bStrafeTrackingFinished = false;
	double PathTargetDistance = 0.0;
	double PathTravel = 0.0;
	double PathSpeed = 0.0;
	double PathStartZ = 0.0;
	double PathBottomZ = 0.0;
	double GroundZ = 0.0;
	float NextFireTime = 0.0f;
	bool bFiring = false;
	TWeakObjectPtr<UAudioComponent> FlightVoice;
	void StopFlightSound();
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
