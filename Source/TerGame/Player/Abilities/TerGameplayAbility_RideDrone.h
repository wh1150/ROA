#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Camera/TerCameraComponent.h"
#include "Combat/Ride/TerRideable.h"
#include "TerGameplayAbility_RideDrone.generated.h"

class AController;
class ATerCharacter;
class UAnimMontage;

/**
 * 점프 공격으로 ITerRideable(기총소사 드론)에 올라탄 동안의 세션 어빌리티.
 * 플레이어 ASC에 임시로 부여되어 한 번 실행되고 끝나면 제거된다.
 * 종료 경로는 하나다: 탑승물이 OnRideEnded를 방송하거나, 이쪽이 취소되면 EndRide(Interrupted)로 탑승물에 알린다.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerGameplayAbility_RideDrone : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_RideDrone();

	/**
	 * 상호작용 실행에서 부르는 진입점(Rest/Portal 세션과 같은 방식). 대상이 ITerRideable이고
	 * 지금 올라탈 수 있을 때만 임시 어빌리티를 부여해 실행한다.
	 */
	static bool Start(ATerCharacter* Character, AActor* Target);

	/**
	 * 탑승 중 공격 입력(좌클릭)이 눌렸을 때 플레이어 ASC가 부른다. 활성 탑승 세션이 있으면 던지기를 시작한다.
	 * 던질 수 없는 상태(올라타는 중, 아직 검이 안 꽂힘, 이미 던지는 중)면 입력은 조용히 무시된다.
	 */
	static void RequestThrow(UAbilitySystemComponent* AbilitySystem);

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	/** 올라탄 뒤 머리에 검이 꽂히기까지의 시간. 이 동안 드론은 당황해 고도를 올린다. */
	UPROPERTY(EditDefaultsOnly, Category="Ride", meta=(ClampMin="0", Units="s"))
	float SwordPlantDelay = 0.6f;

	/** 올라타는 연출 시간: 캐릭터가 포물선을 그리며 드론의 앵커로 뛰어오른다. 0이면 즉시 붙는다. */
	UPROPERTY(EditDefaultsOnly, Category="Ride", meta=(ClampMin="0", Units="s"))
	float MountDuration = 0.4f;

	/** 올라타는 포물선의 최고 높이(직선 이동 위로 더해진다). */
	UPROPERTY(EditDefaultsOnly, Category="Ride", meta=(ClampMin="0", Units="cm"))
	float MountArcHeight = 90.0f;

	/** 좌클릭 후 드론을 놓기까지의 시간(던지는 동작). 몽타주가 Event.Ride.ThrowRelease 이벤트를 보내면 그때 놓는다. */
	UPROPERTY(EditDefaultsOnly, Category="Ride", meta=(ClampMin="0", Units="s"))
	float ThrowReleaseDelay = 0.3f;

	/** 드론을 놓고(차고) 떨어질 때 날린 반대 방향으로 튕겨 나가는 속도. */
	UPROPERTY(EditDefaultsOnly, Category="Ride", meta=(ClampMin="0", Units="cm/s"))
	float LeapBackSpeed = 150.0f;

	UPROPERTY(EditDefaultsOnly, Category="Ride", meta=(ClampMin="0", Units="cm/s"))
	float LeapUpSpeed = 100.0f;

	/** 드론 위 출발 지점에서 찰 방향의 반대쪽(드론 뒤)으로 뛰어가는 수평 거리(Kick 순간까지). */
	UPROPERTY(EditDefaultsOnly, Category="Ride|Kick", meta=(ClampMin="0", Units="cm"))
	float KickBackDistance = 100.0f;

	/** 드론 뒤로 뛰어오르는 포물선의 높이(출발과 Kick 지점을 잇는 직선 위로 더한다). */
	UPROPERTY(EditDefaultsOnly, Category="Ride|Kick", meta=(Units="cm"))
	float KickJumpHeight = 110.0f;

	/** Kick 순간 출발 지점보다 얼마나 내려와 있는지. 발이 드론에 닿는 높이는 이 값과 KickJumpHeight로 맞춘다. */
	UPROPERTY(EditDefaultsOnly, Category="Ride|Kick", meta=(Units="cm"))
	float KickDropHeight = 110.0f;

	/** 마우스 입력이 드론 조준에 반영되는 배율. */
	UPROPERTY(EditDefaultsOnly, Category="Ride|Aim", meta=(ClampMin="0"))
	float AimInputScale = 0.5f;

	/** 조준 상하 한계(도). 드론의 RideAimMinPitch/MaxPitch와 맞춘다. */
	UPROPERTY(EditDefaultsOnly, Category="Ride|Aim", meta=(Units="deg"))
	float AimMinPitch = -80.0f;

	UPROPERTY(EditDefaultsOnly, Category="Ride|Aim", meta=(Units="deg"))
	float AimMaxPitch = 30.0f;

	/** 탑승 몽타주의 Draw 섹션에서 검이 나타나는 손 소켓(카타나 평소 공격과 같은 소켓). */
	UPROPERTY(EditDefaultsOnly, Category="Ride|Sword")
	FName SwordGripSocketName = TEXT("GhostSamurai_Bundle");

	/** 평소 쥐는 방향에 덧붙이는 소켓 기준 회전. 기본값은 칼날을 반대로 돌린 역수 쥐기. */
	UPROPERTY(EditDefaultsOnly, Category="Ride|Sword")
	FRotator SwordGripRotation = FRotator(0.0, 180.0, 0.0);

	/** 연출 카메라가 풀린 뒤 평소 카메라로 넘어가는 동안 마우스 입력(드론 조준)을 무시하는 시간. */
	UPROPERTY(EditDefaultsOnly, Category="Ride|Camera", meta=(ClampMin="0", Units="s"))
	float RideCameraReleaseInputBlock = 0.6f;

	/** 조준점을 찾는 카메라 시선 트레이스 거리. */
	UPROPERTY(EditDefaultsOnly, Category="Ride", meta=(ClampMin="100", Units="cm"))
	float ThrowAimRange = 8000.0f;

private:
	friend class FTerDroneThrowAimTest;
	void BeginThrow();
	void ReleaseThrow();
	/** 표시된 레이저 끝점. 아직 레이저가 없으면 카메라 트레이스를 사용한다. */
	FVector ComputeAimPoint() const;
	/** 발사 순간의 드론 위치에서 저장한 AimPoint로 향하는 방향. */
	FVector DirectionToAimPoint(const FVector& AimPoint) const;
	/** 몽타주에 Air/Kick 섹션이 있으면 드론에서 떨어져 뒤로 뛰어올랐다가 Kick 지점으로 내려오는 경로를 시작한다. */
	bool BeginKickJump(const UAnimMontage& Montage, float Rate);
	UFUNCTION()
	void TickKick();
	/** 탑승물이 정한 연출 카메라를 이 프로필 샷으로 요청한다. 모드가 없으면 아무것도 하지 않는다. */
	FTerCameraRequestHandle PushRideCamera(FGameplayTag ProfileTag);
	/** 연출 카메라가 시점을 잡고 있거나 막 풀려 평소 카메라로 넘어가는 중인지(이때 마우스 입력은 드론 조준에 쓰지 않는다). */
	bool IsRideCameraDirected() const;
	/** Curve를 Time에서 읽어 전역 시간 배율로 둔다. */
	void ApplyRideTimeDilation(const UCurveFloat* Curve, float Time);
	void ResetRideTimeDilation();
	/** 탑승 중 꺼낸 검을 다시 띄운다. */
	void StowRideSword();
	UFUNCTION()
	void TickAim();

	UFUNCTION()
	void HandleThrowReleaseEvent(FGameplayEventData Payload);

	bool IsSessionCurrent() const;
	void Abort();
	/** 앵커까지 뛰어오르는 연출을 시작한다. 끝나면 FinishMount에서 붙는다. */
	void BeginMount();
	/** 몽타주에 Air/Grab/Land/Plant(선택: Draw) 섹션이 있으면 그 시작 시각으로 이번 탑승의 타이밍을 정한다. */
	void ApplyMountMontageTiming(const UAnimMontage& Montage, float Rate);
	UFUNCTION()
	void TickMount();
	void MoveRider(ATerCharacter& Character, const FVector& Location, const FQuat& Rotation);
	void FinishMount();
	/** 내리찍으려고 두 손을 들 때 검을 손에 역수로 꺼낸다. */
	void HandleSwordDraw();
	void HandleSwordPlanted();
	void HandleRideEnded(ETerRideEndReason Reason);
	void HandleInvalidState(FGameplayTag Tag, int32 Count);

	UFUNCTION()
	void HandleActorEndPlay(AActor* Actor, EEndPlayReason::Type Reason);

	TWeakObjectPtr<ATerCharacter> RideCharacter;
	TWeakObjectPtr<AActor> RideTarget;
	TWeakObjectPtr<AController> RideController;
	TWeakObjectPtr<UAbilitySystemComponent> RideASC;
	TWeakObjectPtr<UWorld> RideWorld;
	FDelegateHandle DeadHandle;
	FDelegateHandle ReactingHandle;
	FDelegateHandle GuardStunHandle;
	FDelegateHandle RideEndedHandle;
	FTimerHandle SwordPlantTimer;
	FTimerHandle SwordDrawTimer;
	FTimerHandle MountTimer;
	FTimerHandle ThrowTimer;
	FTimerHandle KickTimer;
	/** 좌클릭한 순간 레이저가 가리킨 월드 지점. 카메라와 드론 발사의 공통 목표다. */
	FVector ThrowAimPoint = FVector::ZeroVector;
	FVector KickStartLocation = FVector::ZeroVector;
	FVector KickLocation = FVector::ZeroVector;
	double KickStartTime = 0.0;
	float ActiveKickAirTime = 0.0f;
	float ActiveKickTime = 0.0f;
	/** 차기 경로를 어빌리티가 직접 움직이는 중인지(몽타주에 Air/Kick 섹션이 있을 때). */
	bool bKickJump = false;
	/** 올라타기·차기 위치를 매 프레임 움직이는 태스크(슬로우모션에서도 끊기지 않게 타이머 대신 쓴다). */
	TWeakObjectPtr<class UTerAbilityTask_RideAimTick> MountTickTask;
	TWeakObjectPtr<class UTerAbilityTask_RideAimTick> KickTickTask;
	TWeakObjectPtr<const UCurveFloat> MountTimeDilationCurve;
	TWeakObjectPtr<const UCurveFloat> ThrowTimeDilationCurve;
	/** 이 탑승이 전역 시간 배율을 바꿨는지(끝날 때 1로 되돌린다). */
	bool bTimeDilated = false;
	TWeakObjectPtr<UTerCameraComponent> RideCamera;
	FTerCameraRequestHandle MountCameraRequest;
	/** 조종 중 어깨 너머 카메라. 이 카메라가 있으면 마우스 입력은 카메라가 잡아 둔 외부 회전 변화량에서 읽는다. */
	FTerCameraRequestHandle SteerCameraRequest;
	/** 차기 연출 카메라. 어빌리티가 끝난 뒤에도 샷이 끝날 때까지 남으므로 타이머가 지운다. */
	FTerCameraRequestHandle KickCameraRequest;
	double CameraInputBlockUntil = 0.0;
	// 조종: 마우스 입력은 드론의 목표 조준(DroneAim)을 움직이고, 카메라는 드론이 실제로 보는 방향을 강제로 따라 본다.
	FRotator DroneAim = FRotator::ZeroRotator;
	FRotator LastControlRotation = FRotator::ZeroRotator;
	bool bSteering = false;
	TWeakObjectPtr<class UTerRideAimComponent> AimComponent;
	TWeakObjectPtr<UAnimMontage> ThrowMontage;
	TWeakObjectPtr<class UAbilityTask_WaitGameplayEvent> ThrowReleaseTask;
	FVector LeapDirection = FVector::ForwardVector;
	bool bCreatedAimComponent = false;
	bool bThrowing = false;
	bool bThrowReleased = false;
	/** 던지고 뛰어내리는 종료인지(EndAbility에서 캐릭터를 튕겨 낸다). */
	bool bLeapOff = false;
	TWeakObjectPtr<USceneComponent> MountAnchor;
	FTransform MountRelative = FTransform::Identity;
	FVector MountStartLocation = FVector::ZeroVector;
	FQuat MountStartRotation = FQuat::Identity;
	double MountStartTime = 0.0;
	TWeakObjectPtr<UAnimMontage> MountMontage;
	/** 이번 탑승에 쓰는 타이밍. BeginMount마다 기본값(UPROPERTY)이나 몽타주 섹션에서 다시 정한다. */
	float ActiveTakeoffDelay = 0.0f;
	float ActiveMountDuration = 0.0f;
	/** 도약부터 손을 짚기까지(몽타주 타이밍일 때). 이때까지 드론 높이를 따라잡는다. */
	float ActiveGrabTime = 0.0f;
	float ActiveSwordPlantDelay = 0.0f;
	/** 몽타주 시작부터 검을 꺼내기까지. 음수면 꺼내지 않는다. */
	float ActiveSwordDrawDelay = -1.0f;
	/** 이 탑승이 검을 손에 꺼냈는지(끝날 때 다시 넣는다). */
	bool bSwordDrawn = false;
	/** 몽타주 섹션이 타이밍을 정했는지. 이때는 몸의 회전을 애니메이션이 맡는다. */
	bool bMountTimedByMontage = false;
	uint8 PreviousMovementMode = 0;
	uint8 PreviousCustomMode = 0;
	TEnumAsByte<ECollisionEnabled::Type> PreviousCapsuleCollision = ECollisionEnabled::QueryAndPhysics;
	bool bPreviousControllerYaw = false;
	bool bInputLocked = false;
	bool bMovementLocked = false;
	bool bAttached = false;
	/** 탑승물이 아직 탑승 중이라 EndRide로 알려야 하는지. 탑승물이 끝낸 경우 false. */
	bool bRideBegun = false;
	bool bEnding = false;
};
