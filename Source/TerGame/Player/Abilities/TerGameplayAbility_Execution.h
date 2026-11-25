#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "Camera/TerCameraComponent.h"
#include "Combat/Execution/TerExecutionTarget.h"
#include "TerGameplayAbility_Execution.generated.h"

class AController;
class ATerCharacter;
class UAnimMontage;

/**
 * 쓰러진 대상(ITerExecutionTarget)에 올라타 머리를 마구 베고 백플립으로 떨어져 나오는 연출 처형 세션.
 * 상호작용 실행에서 임시로 부여되어 한 번 실행되고 끝나면 제거된다(RideDrone/Portal과 같은 방식).
 * 플레이어 쪽 상태(이동·부착·몽타주·검·카메라·시간 배율·입력 잠금)는 이 어빌리티가 전부 소유하고 EndAbility에서만 되돌린다.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerGameplayAbility_Execution : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_Execution();

	/** 대상이 지금 처형될 수 있을 때만 임시 어빌리티를 부여해 실행한다. */
	static bool Start(ATerCharacter* Character, AActor* Target);

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	/** 정면에서 몸체 위 앵커까지 오르는 시간. 이 시각에 Buck이 시작된다. */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Timing", meta=(ClampMin="0.3", Units="s"))
	float ClimbDuration = 1.6f;

	/** 오르는 경로를 마치고 몸체에 붙는 시각(오르기 몽타주의 Land 섹션이 있으면 그 시각). */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Timing", meta=(ClampMin="0.2", Units="s"))
	float ClimbPathTime = 1.3f;

	UPROPERTY(EditDefaultsOnly, Category="Execution|Timing", meta=(ClampMin="0.1", Units="s"))
	float BuckDuration = 2.0f;

	UPROPERTY(EditDefaultsOnly, Category="Execution|Timing", meta=(ClampMin="0.1", Units="s"))
	float SlamDuration = 0.8f;

	/** Slam 시작부터 몸이 바닥에 닿는 순간까지. 대상의 낙하 곡선과 맞춘다. */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Timing", meta=(ClampMin="0", Units="s"))
	float SlamImpactDelay = 0.35f;

	/** 머리 위로 옮겨 마구 베고 마지막 자세를 잡기까지. */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Timing", meta=(ClampMin="0.2", Units="s"))
	float SlashDuration = 2.4f;

	/** Slash 시작 기준 베기가 머리에 박히는 시각들. 마구 베기 몽타주의 타격 프레임과 맞춘다. */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Timing")
	TArray<float> SlashHitTimes = {0.62f, 1.02f, 1.62f};

	/** 뛰어내리기 시작부터 최종 폭발까지. */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Timing", meta=(ClampMin="0", Units="s"))
	float FinaleDelay = 0.3f;

	/** 백플립이 땅에 닿기까지(몽타주에 Land 섹션이 있으면 그 시각). */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Timing", meta=(ClampMin="0.2", Units="s"))
	float LeapAirTime = 0.95f;

	/** 착지 뒤 몽타주가 끝나기를 기다리는 최대 시간. */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Timing", meta=(ClampMin="0.2", Units="s"))
	float LeapTimeout = 2.0f;

	/** 앵커를 바꿀 때(몸체 → 머리) 새 자리로 옮겨 가는 시간. */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Move", meta=(ClampMin="0", Units="s"))
	float AnchorBlendTime = 0.35f;

	/** 오르는 경로가 지나는 대상 오른쪽 거리(정면 → 우측 → 몸체 위). */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Move", meta=(Units="cm"))
	float ClimbSideOffset = 230.0f;

	UPROPERTY(EditDefaultsOnly, Category="Execution|Move", meta=(ClampMin="0", Units="cm"))
	float ClimbArcHeight = 120.0f;

	/** 머리에서 뒤로 넘어 떨어지는 수평 거리. */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Leap", meta=(ClampMin="0", Units="cm"))
	float LeapBackDistance = 380.0f;

	/** 백플립 포물선의 최고 높이(출발과 착지를 잇는 직선 위로). */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Leap", meta=(ClampMin="0", Units="cm"))
	float LeapJumpHeight = 230.0f;

	/** 마지막 베기가 박히는 순간의 슬로우모션(배율, 게임 시간 길이). */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Slow Motion", meta=(ClampMin="0.05", ClampMax="1"))
	float SlashTimeDilation = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category="Execution|Slow Motion", meta=(ClampMin="0", Units="s"))
	float SlashSlowMotionTime = 0.1f;

	UPROPERTY(EditDefaultsOnly, Category="Execution|Slow Motion", meta=(ClampMin="0.05", ClampMax="1"))
	float FinaleTimeDilation = 0.35f;

	UPROPERTY(EditDefaultsOnly, Category="Execution|Slow Motion", meta=(ClampMin="0", Units="s"))
	float FinaleSlowMotionTime = 0.25f;

	/** 베기 동안 검을 쥐는 손 소켓(평소 카타나 공격과 같은 소켓, 정방향). */
	UPROPERTY(EditDefaultsOnly, Category="Execution|Sword")
	FName SwordGripSocketName = TEXT("GhostSamurai_Bundle");

	UPROPERTY(EditDefaultsOnly, Category="Execution|Sword")
	FRotator SwordGripRotation = FRotator::ZeroRotator;

private:
	friend class FTerExecutionAbilityTest;
	friend class FTerMuleHackingExecutionTest;
	enum class EEvent : uint8 { Beat, Release, End, Camera };
	struct FTimelineEvent
	{
		double Time = 0.0;
		EEvent Kind = EEvent::Beat;
		ETerExecutionBeat Beat = ETerExecutionBeat::Climb;
		/** Camera 이벤트의 CameraCues 인덱스. */
		int32 Cue = INDEX_NONE;
	};

	bool IsSessionCurrent() const;
	void Abort();
	void BuildTimeline();
	UFUNCTION()
	void TickExecution();
	void EnterBeat(ETerExecutionBeat Beat);
	void UpdateClimb(double Time);
	void UpdateAttached(double Time);
	void UpdateLeap(double Time);
	/** 대상에게 이 비트의 앵커를 받아 둔다. 없으면 false. */
	bool QueryAnchor(ETerExecutionBeat Beat);
	/** 받아 둔 앵커에 붙인다. bBlend면 지금 자리에서 AnchorBlendTime 동안 옮겨 간다. */
	void AttachToAnchor(bool bBlend);
	/** 대상이 정한 이 비트의 몽타주를 재생하고 이전 비트 몽타주를 넘겨받는다. */
	void PlayBeatMontage(ETerExecutionBeat Beat);
	void BeginLeap();
	void ReleaseLeap();
	void PushCamera(FGameplayTag ProfileTag);
	/** 대상 큐가 없을 때만 비트가 정한 기본 샷으로 바꾼다. */
	void PushBeatCamera(FGameplayTag ProfileTag);
	void FireCameraCue(int32 CueIndex);
	void PlayShake(bool bHeavy, bool bFinale = false, float Scale = 1.0f) const;
	void StartSlowMotion(float Dilation, float GameDuration);
	void ResetTimeDilation();
	void StowSword();
	void HandleInvalidState(FGameplayTag Tag, int32 Count);
	UFUNCTION()
	void HandleActorEndPlay(AActor* Actor, EEndPlayReason::Type Reason);

	TWeakObjectPtr<ATerCharacter> ExecCharacter;
	TWeakObjectPtr<AActor> ExecTarget;
	TWeakObjectPtr<AController> ExecController;
	TWeakObjectPtr<UAbilitySystemComponent> ExecASC;
	TWeakObjectPtr<UWorld> ExecWorld;
	TWeakObjectPtr<UTerCameraComponent> ExecCamera;
	TWeakObjectPtr<class UTerAbilityTask_RideAimTick> TickTask;
	/** 지금 재생 중인 비트 몽타주(다음 비트 몽타주가 이어받거나 끝날 때 멈춘다). */
	TWeakObjectPtr<UAnimMontage> ActiveMontage;
	TWeakObjectPtr<UAnimMontage> LeapMontage;
	TWeakObjectPtr<USceneComponent> Anchor;
	FDelegateHandle DeadHandle;
	FDelegateHandle ReactingHandle;
	FDelegateHandle GuardStunHandle;
	FTerCameraRequestHandle CameraRequest;
	TArray<FTimelineEvent> Timeline;
	/** 대상이 준 카메라 컷·셰이크 큐(처형 시작 때 복사). */
	TArray<FTerExecutionCameraCue> CameraCues;
	int32 NextEvent = 0;
	int32 SlashHitIndex = 0;
	double StartTime = 0.0;
	ETerExecutionBeat CurrentBeat = ETerExecutionBeat::Climb;
	double BeatStartTime = 0.0;
	// 올라타기 경로(월드).
	FVector ClimbStartLocation = FVector::ZeroVector;
	FQuat ClimbStartRotation = FQuat::Identity;
	FVector ClimbSidePoint = FVector::ZeroVector;
	float ActiveClimbPathTime = 1.0f;
	// 부착 중 새 앵커 자리로 옮겨 가는 블렌드(소켓 기준).
	FName AnchorSocket;
	FTransform AnchorRelative = FTransform::Identity;
	FTransform BlendFromRelative = FTransform::Identity;
	double AnchorBlendStart = 0.0;
	// 백플립.
	FVector LeapStart = FVector::ZeroVector;
	FVector LeapEnd = FVector::ZeroVector;
	FVector LeapDirection = FVector::ForwardVector;
	double LeapStartTime = 0.0;
	float ActiveLeapAirTime = 0.95f;
	bool bLeapGrounded = false;
	bool bLeaping = false;
	bool bLeapReleased = false;
	double SlowMotionUntil = -1.0;
	bool bTimeDilated = false;
	bool bSwordDrawn = false;
	bool bAttached = false;
	bool bExecutionBegun = false;
	bool bHackingExecution = false;
	struct FEyeState
	{
		TWeakObjectPtr<class USkeletalMeshComponent> Mesh;
		FName Name;
		float Weight = 0;
		int32 ForcedLOD = 0;
	};
	TArray<FEyeState> ClosedEyes;
	float PreviousTimeDilation = 1;
	UPROPERTY(Transient) TSubclassOf<class UAnimInstance> PreviousAnimClass;
	bool bCompleted = false;
	/** 복귀 큐로 이미 평소 카메라에 넘겼다(이후 컷 없음, EndAbility는 요청을 다시 지우지 않는다). */
	bool bCameraReturned = false;
	TEnumAsByte<ECollisionEnabled::Type> PreviousCapsuleCollision = ECollisionEnabled::QueryAndPhysics;
	bool bCapsuleLocked = false;
	bool bPreviousControllerYaw = false;
	/** 착지하며 컨트롤러 요 회전을 이미 되돌렸는지. */
	bool bYawRestored = false;
	bool bInputLocked = false;
	bool bMovementLocked = false;
	bool bEnding = false;
};
