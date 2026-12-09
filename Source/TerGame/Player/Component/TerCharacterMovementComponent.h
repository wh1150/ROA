#pragma once

#include "Character/Movement/TerGroundingCharacterMovementComponent.h"
#include "Engine/EngineTypes.h"
#include "Containers/Ticker.h"
#include "GameplayTagContainer.h"
#include "Player/Data/TerAnimSpeedMatch.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerCharacterMovementComponent.generated.h"

class UCurveFloat;
class UAnimMontage;
class UTerPlayerCombatComponent;
class UEnhancedInputComponent;
class UInputAction;
class UTerCharacterMovementProfile;
class UTerMovementModifierSet;
struct FTerDirectionalSpeeds;
struct FTerPlayerUIDashRequest;
struct FTransformTrajectory;

UENUM(BlueprintType)
enum class ETerLocomotionGait : uint8
{
	Walk,
	Run,
	Sprint
};

UENUM(BlueprintType)
enum class ETerMovementStickMode : uint8
{
	FixedSpeedSingleGait,
	FixedSpeedWalkRun,
	VariableSpeedSingleGait,
	VariableSpeedWalkRun
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerLocomotionInputState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Ter|Locomotion")
	bool bWantsToSprint = false;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Locomotion")
	bool bWantsToWalk = false;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Locomotion")
	bool bWantsToStrafe = false;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Locomotion")
	bool bWantsToAim = false;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Locomotion")
	bool bWantsToCrouch = false;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FTerSprintStateChanged, bool);

/** Latest collision facts read by the player debug component's Capsule mode. */
struct FTerMovementCollisionDebug
{
	TWeakObjectPtr<const AActor> ImpactActor;
	FVector ImpactNormal = FVector::ZeroVector;
	double ImpactTime = -1.0;
	/** Airborne root motion was shortened in front of this enemy. */
	TWeakObjectPtr<const APawn> StopPawn;
	double StopGap = 0.0;
	double StopRemovedSpeed = 0.0;
	double StopTime = -1.0;
};

/** Applies the GASP locomotion policy before CharacterMovement consumes input. */
UCLASS()
class TERGAME_API UTerCharacterMovementComponent : public UTerGroundingCharacterMovementComponent
{
	GENERATED_BODY()

public:
	/** Sprint gait or dash with Sprint input held. Broadcast only when the value changes. */
	FTerSprintStateChanged OnSprintStateChanged;

	bool IsSprintStateActive() const;
	virtual void SetComponentTickEnabled(bool bEnabled) override;

	void SetInteractionApproach(bool bEnabled)
	{
		bInteractionApproach = bEnabled;
		InteractionApproachSpeed = 150.0f;
		InteractionApproachInput = FVector::ZeroVector;
	}

	void SetInteractionApproachSpeed(float Speed) { InteractionApproachSpeed = Speed; }
	void SetInteractionApproachInput(const FVector& Direction) { InteractionApproachInput = Direction; }
	bool IsInteractionApproaching() const { return bInteractionApproach; }
	void SetGASPCharacterTurnInPlace(float CurrentYaw, float TargetYaw, float TurnSpeed);
	void ClearGASPCharacterTurnInPlace();
	bool ApplyGASPCharacterTurnTrajectory(FTransformTrajectory& Trajectory) const;

	/** Replaces the input binding and clears the previous Sprint notification; null unbinds input. */
	void InitializeLocomotion(UEnhancedInputComponent* InputComponent, const UInputAction* MoveAction,
		const UInputAction* WorldSpaceMoveAction, const UInputAction* SprintAction);

	UFUNCTION(BlueprintPure, Category="Ter|Locomotion")
	const UTerCharacterMovementProfile* GetLocomotionData() const;

	FVector2D GetMovementInputScaleValue(const FVector2D& Input) const;
	bool HasMovementInput() const;
	FVector GetWorldMovementInput() const;
	/** Shared camera-relative yaw used by direct input, input snapshots, and attack rotation. */
	float GetMovementReferenceYaw() const;
	/** Updates the camera-relative yaw, optionally holding the previous basis until movement input is released. */
	void UpdateMovementReferenceYaw(float ControlYaw, bool bPreserveWhileInputHeld);
	void ApplySpatialTransition(const FTransform& Transform);
	void SetFixedCameraMovementFacing(bool bEnabled) { bFixedCameraMovementFacing = bEnabled; }
	void SetDroneKickRecoveryActive(bool bActive) { bDroneKickRecoveryActive = bActive; }

	/** Bypass Offset Root Bone while guarding or facing is controlled by a fixed camera or drone kick. */
	UFUNCTION(BlueprintPure, Category="Ter|Locomotion", meta=(BlueprintThreadSafe))
	bool ShouldDisableOffsetRootBone() const { return bGuardMovement || bFixedCameraMovementFacing || bDroneKickRecoveryActive; }
	void SetSprintRequested(bool bRequested);
	bool IsSprintInputHeld() const;
	bool CanStartJumpAttack() const;
	bool GetJumpAttackHeight(float& OutHeight) const;
	bool IsJumpAttacking() const { return bJumpAttacking; }
	bool IsJumpAttackDescending() const { return bJumpAttackDescending; }
	bool IsJumpAttackLandingSliding() const { return bJumpAttackLandingSliding; }
	bool IsJumpAttackForwardBlocked() const { return bJumpAttackForwardBlocked; }
	float GetJumpAttackStartHeight() const { return JumpAttackStartHeight; }
	float GetJumpAttackTargetDistance() const { return JumpAttackTargetDistance; }
	float GetJumpAttackTravelledDistance() const;
	float GetJumpAttackForwardSpeed() const { return JumpAttackForwardSpeed; }
	void BeginJumpAttack(UAnimMontage* Montage);
	void StartJumpAttackDescent();
	void EndJumpAttack(bool bLanded = false);
	void StopJumpAttackLandingSlide();
	virtual float GetGravityZ() const override;
	virtual FVector NewFallVelocity(const FVector& InitialVelocity, const FVector& Gravity, float DeltaTime) const override;
	void ToggleWalk();
	void ToggleStrafe();
	void SetAimRequested(bool bRequested);
	/** Override values of 0 or less use the movement profile's Attack Aim Assist search settings. */
	void BeginAttackRotation(float SearchDistanceOverride = 0.0f, float SearchHalfAngleOverride = 0.0f);
	void EndAttackRotation();
	/** Steers toward this attack's auto-selected target's current location, even after the hit starts. */
	void BeginAttackAimGuide(float RotationSpeed, float StopDistance, float MaxAngle);
	void EndAttackAimGuide() { bAttackAimGuideActive = false; }
	bool IsAttackAimGuideActive() const { return bAttackAimGuideActive; }
	/** This attack's auto-selected target; kept until the next attack starts. */
	AActor* GetAttackAimGuideTarget() const { return AttackAimGuideTarget.Get(); }
	const FTerMovementCollisionDebug& GetCollisionDebug() const { return CollisionDebug; }
	void EndAttackAimAssist();
	AActor* GetAttackAimAssistTarget() const { return AttackAimAssistTarget.Get(); }
	float GetAttackAimAssistTimeRemaining() const { return AttackAimAssistTimeRemaining; }
	float GetAttackAimAssistYaw() const { return AttackAimAssistYaw; }
	void BeginAttackRotationWindow() { bAttackRotationWindowActive = true; }
	void EndAttackRotationWindow() { bAttackRotationWindowActive = false; }
	/** Guard forces the walk gait and faces the control rotation (lock-on target or camera). */
	void SetGuardMovement(bool bEnabled) { bGuardMovement = bEnabled; }

	/** True while guarding (including guard stun); the AnimBP uses it for the shared guard blend space. */
	UFUNCTION(BlueprintPure, Category="Ter|Locomotion", meta=(BlueprintThreadSafe))
	bool IsGuardMovement() const { return bGuardMovement; }

	/** 정지 가드 회전의 발 동작용 값입니다. 왼쪽 -1, 정지 0, 오른쪽 1입니다. */
	UFUNCTION(BlueprintPure, Category="Ter|Locomotion", meta=(BlueprintThreadSafe))
	float GetGuardTurnDirection() const { return GuardTurnDirection; }

	UFUNCTION(BlueprintPure, Category="Ter|Locomotion", meta=(BlueprintThreadSafe))
	float GetGuardTurnPlayRate() const { return GuardTurnPlayRate; }
	bool StartDash(const FVector& Direction, float Speed, float Duration, const UCurveFloat* SpeedCurve);
	void EndDash(bool bRequestSprint);
	FSimpleMulticastDelegate OnDashFinished;
	bool CanDashAttack() const;
	void ConsumeDashAttack() { DashAttackWindowEnd = 0.0; }

	UFUNCTION(BlueprintPure, Category="Ter|Dash")
	bool IsDashing() const { return bIsDashing; }

	// --- 실제 대쉬 시작 시 확정한 월드 방향. 종료 후에도 마지막 방향을 유지한다.
	FVector GetDashWorldDirection() const { return DashDirection; }

	/** 카메라 좌우 입력 배율입니다. 지면 이동 중에만 속도에 비례해 MovingLookYawScale까지 줄고, 조준·포커스·대시 중에는 1입니다. */
	float GetMovingLookYawScale() const;

	/** X is Forward and Y is Right, captured relative to the facing at dash start. */
	UFUNCTION(BlueprintPure, Category="Ter|Dash")
	FVector2D GetDashLocalDirection() const { return DashLocalDirection; }

	UFUNCTION(BlueprintPure, Category="Ter|Dash")
	float GetDashDuration() const { return DashDuration; }

	UFUNCTION(BlueprintPure, Category="Ter|Dash")
	float GetDashProgress() const;

	UFUNCTION(BlueprintPure, Category="Ter|Dash")
	int32 GetDashAnimationIndex() const { return DashAnimationIndex == INDEX_NONE ? 0 : DashAnimationIndex; }

	UFUNCTION(BlueprintPure, Category="Ter|Dash")
	int32 GetDashCharges() const;

	// --- 기본 프로필 + GAS 보너스를 적용한 최대 대쉬 횟수.
	UFUNCTION(BlueprintPure, Category="Ter|Dash")
	int32 GetMaxDashCharges() const;

	// --- 게임플레이 변경/늦은 HUD 요청에 현재 횟수 스냅샷을 발행한다.
	void BroadcastDashCharges(bool bForce = false) const;

	UFUNCTION(BlueprintPure, Category="Ter|Dash")
	float GetDashRechargeTimeRemaining() const { return DashRechargeTimeRemaining; }

	// --- 기본 프로필에서 GAS 감소량을 뺀 재충전 시간. 0 이하면 재충전 없이 무제한이며, 감소 후에도 최소 0.25초를 유지한다.
	UFUNCTION(BlueprintPure, Category="Ter|Dash")
	float GetDashRechargeTime() const;

	// --- 지금 대쉬하면 나올 속도(cm/s): 프로필 DashSpeed × GAS 대쉬 거리 배율.
	UFUNCTION(BlueprintPure, Category="Ter|Dash")
	float GetEffectiveDashSpeed() const;

	virtual float GetMaxSpeed() const override;

	UFUNCTION(BlueprintPure, Category="Ter|Locomotion")
	bool ShouldBlockMovementInput() const;

	UFUNCTION(BlueprintPure, Category="Ter|Locomotion")
	ETerLocomotionGait GetLocomotionGait() const { return Gait; }

	/** 모션 매칭 속도 보정값입니다. ABP의 Pose History, Motion Matching, Stride Warping에 연결합니다. */
	UFUNCTION(BlueprintPure, Category="Ter|Locomotion", meta=(BlueprintThreadSafe))
	FTerAnimSpeedMatch GetAnimSpeedMatch() const
	{
		FTerAnimSpeedMatch Result = AnimSpeedMatch;
		if (Velocity.SizeSquared2D() < 1.0)
		{
			Result.StrideScale = 1.0f;
		}
		return Result;
	}

	UFUNCTION(BlueprintPure, Category="Ter|Locomotion")
	FTerLocomotionInputState GetLocomotionInputState() const { return LocomotionInputState; }

	UFUNCTION(BlueprintCallable, Category="Ter|Locomotion")
	void SetLocomotionInputState(const FTerLocomotionInputState& InputState) { LocomotionInputState = InputState; }

	/** Removes the movement, locomotion and rotation state tags this component added to the ASC. */
	void ClearStateTags();

	/** Takes ownership of existing move ignores and restores each only after the capsule separates. */
	void DeferActorCollisionRestore(const TArray<TWeakObjectPtr<AActor>>& Actors);
	/** Transfers a pending ignore back to its caller without changing the capsule's ignore flag. */
	bool ClaimDeferredActorCollisionRestore(AActor* Actor);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;
	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;
	virtual void PhysWalking(float DeltaTime, int32 Iterations) override;
	virtual void PhysFalling(float DeltaTime, int32 Iterations) override;
	virtual void HandleImpact(const FHitResult& Hit, float TimeSlice = 0.0f, const FVector& MoveDelta = FVector::ZeroVector) override;
	virtual FVector CalcAnimRootMotionVelocity(const FVector& RootMotionDeltaMove, float DeltaSeconds, const FVector& CurrentVelocity) const override;
	virtual void PhysicsRotation(float DeltaTime) override;
	virtual void OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity) override;

private:
	// Mutable because CalcAnimRootMotionVelocity is const; only debug readers use it.
	mutable FTerMovementCollisionDebug CollisionDebug;
	void UpdateDeferredActorCollisionRestores();
	void ClearDeferredActorCollisionRestores();
	TArray<TWeakObjectPtr<AActor>> PendingActorCollisionRestores;

	void SetSprintStateActive(bool bActive);
	bool bSprintStateActive = false;

	bool bInteractionApproach = false;
	float InteractionApproachSpeed = 150.0f;
	FVector InteractionApproachInput = FVector::ZeroVector;
	float GASPCharacterTurnRemainingYaw = 0.0f;
	float GASPCharacterTurnSpeed = 0.0f;
	FQuat GASPCharacterTurnMeshFacing = FQuat::Identity;
	bool bJumpAttacking = false;
	bool bJumpAttackDescending = false;
	FVector JumpAttackForwardDirection = FVector::ZeroVector;
	TWeakObjectPtr<UAnimMontage> JumpAttackMontage;
	FVector::FReal JumpAttackRiseStartZ = 0.0;
	float JumpAttackRiseStartTime = 0.0f;
	float JumpAttackRiseEndTime = 0.0f;
	bool bJumpAttackForwardBlocked = false;
	FVector JumpAttackStartLocation = FVector::ZeroVector;
	float JumpAttackStartHeight = 0.0f;
	float JumpAttackTargetDistance = 0.0f;
	float JumpAttackTravelledDistance = 0.0f;
	float JumpAttackForwardSpeed = 0.0f;
	float JumpAttackForwardTimeRemaining = 0.0f;
	bool bJumpAttackLandingSliding = false;
	float JumpAttackLandingSlideDistance = 0.0f;
	float JumpAttackLandingSlideDuration = 0.0f;
	float JumpAttackLandingSlideElapsed = 0.0f;
	FVector JumpAttackLandingSlideDirection = FVector::ZeroVector;
	TWeakObjectPtr<UTerPlayerCombatComponent> JumpAttackLandingSlideCombat;
	bool GetJumpAttackGroundHit(const FVector& CapsuleLocation, FHitResult& OutHit) const;

	/** Ticker callback; recharge follows shared Player time, not the ticker delta. */
	bool UpdateDashCharges(float DeltaTime);
	void UpdateLocomotion(const FVector& PendingInput);
	void UpdateAnimSpeedMatch(float DeltaTime);
	void UpdateSmoothedMovementReferenceYaw(float DeltaTime);
	bool GetLockOnFacingYaw(float& OutYaw) const;
	/** Attack-only lock-on facing; the target may supply its own attack aim point. */
	bool GetLockOnAttackFacingYaw(float& OutYaw) const;
	AActor* FindAttackAimAssistTarget(float SearchDistance, float SearchHalfAngle, float& OutYaw, FString* OutDebugResult) const;
	bool GetAttackAimGuideYaw(float& OutYaw);
	float GetAttackRotationYaw(float DeltaTime, float& OutRotationDelta);
	ETerLocomotionGait CalculateDesiredGait(const FVector& PendingInput) const;
	float CalculateDirectionalSpeed(const FTerDirectionalSpeeds& Speeds, bool bUseDirectionalSpeed) const;
	void SetStateTag(FGameplayTag& CurrentTag, const FGameplayTag& NewTag);
	void CorrectAttackWallPenetration(float DeltaSeconds, const FVector& OldLocation);

	UPROPERTY(EditDefaultsOnly, Category="Ter|Attack Wall Correction",
		meta=(ToolTip="모든 행동 상태에서 상체의 벽 접근을 검사하고 캐릭터를 뒤로 보정합니다."))
	bool bEnableAttackWallCorrection = true;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Attack Wall Correction",
		meta=(ToolTip="검사할 머리·가슴 등의 실제 스켈레톤 본 이름입니다. 목록이 비어 있으면 검사하지 않습니다."))
	TArray<FName> AttackWallProbeBones;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Attack Wall Correction",
		meta=(ToolTip="검사할 오브젝트 타입 목록입니다. 대상과 캐릭터 캡슐이 서로 Block하는 경우에만 보정합니다. 목록이 비어 있으면 검사하지 않습니다."))
	TArray<TEnumAsByte<EObjectTypeQuery>> AttackWallObjectTypes = {
		UEngineTypes::ConvertToObjectType(ECC_WorldStatic),
		UEngineTypes::ConvertToObjectType(ECC_WorldDynamic)
	};

	UPROPERTY(EditDefaultsOnly, Category="Ter|Attack Wall Correction", meta=(ClampMin="0.1", Units="cm",
		ToolTip="각 본 주변을 검사하는 스피어의 반경입니다."))
	float AttackWallProbeRadius = 15.0f;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Attack Wall Correction", meta=(ClampMin="0.0", Units="cm",
		ToolTip="검사할 본 위치에서 캐릭터 전방으로 추가 확보할 여유 거리입니다."))
	float AttackWallClearance = 5.0f;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Attack Wall Correction", meta=(ClampMin="0.0", Units="cm/s",
		ToolTip="해당 업데이트의 전진 이동을 되돌리는 거리 외에 추가로 후퇴하는 보정 속도입니다. 0이면 검사와 보정을 수행하지 않습니다."))
	float AttackWallCorrectionSpeed = 150.0f;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Attack Wall Correction", meta=(ClampMin="0.0", Units="cm",
		ToolTip="벽이 연속으로 감지되는 동안 추가 후퇴할 수 있는 최대 누적 거리입니다. 벽이 감지되지 않으면 초기화됩니다. 0이면 검사와 보정을 수행하지 않습니다."))
	float AttackWallMaxCorrectionDistance = 60.0f;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Locomotion")
	TObjectPtr<UTerCharacterMovementProfile> LocomotionData;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Locomotion")
	TObjectPtr<UTerMovementModifierSet> MovementModifierSet;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Locomotion")
	ETerMovementStickMode MovementStickMode = ETerMovementStickMode::FixedSpeedSingleGait;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Locomotion", meta=(ClampMin="0.0", ClampMax="1.0"))
	float AnalogWalkRunThreshold = 0.7f;

	UPROPERTY(VisibleInstanceOnly, Category="Ter|Locomotion")
	ETerLocomotionGait Gait = ETerLocomotionGait::Run;

	UPROPERTY(VisibleInstanceOnly, Category="Ter|Locomotion")
	FTerLocomotionInputState LocomotionInputState;

	/** 현재 적용 중인 모션 매칭 속도 보정값입니다. PIE 중 디테일 패널에서 확인합니다. */
	UPROPERTY(VisibleInstanceOnly, Category="Ter|Locomotion")
	FTerAnimSpeedMatch AnimSpeedMatch;

	FTerAnimSpeedMatch AnimSpeedMatchTarget;
	FVector AnimStrideDirection = FVector(0.0, 1.0, 0.0);

	UPROPERTY(Transient)
	TObjectPtr<const UInputAction> MoveInputAction;

	UPROPERTY(Transient)
	TObjectPtr<const UInputAction> WorldSpaceMoveInputAction;

	UPROPERTY(Transient)
	TObjectPtr<const UInputAction> SprintInputAction;

	UPROPERTY(Transient)
	TObjectPtr<const UCurveFloat> DashSpeedCurve;

	TWeakObjectPtr<UEnhancedInputComponent> LocomotionInputComponent;
	bool bIsDashing = false;
	int32 DashAnimationIndex = INDEX_NONE;
	int32 UsedDashCharges = 0;

	// --- 변경 없는 상태 메시지 중복 발행을 막는다. 늦은 HUD 요청은 bForce로 스냅샷을 받는다.
	mutable int32 LastDashCharges = INDEX_NONE;
	mutable int32 LastMaxDashCharges = INDEX_NONE;
	mutable bool bLastCanDash = false;
	float DashRechargeTimeRemaining = 0.0f;
	double NextDashRechargeTime = -1.0;
	FTSTicker::FDelegateHandle DashRechargeTickerHandle;
	bool bAttackRotationAllowed = false;
	bool bAttackRotationWindowActive = false;
	TWeakObjectPtr<AActor> AttackAimAssistTarget;
	TWeakObjectPtr<AActor> PreviousAttackAimAssistTarget;
	float AttackAimAssistYaw = 0.0f;
	float AttackAimAssistTimeRemaining = 0.0f;
	// Kept for the whole attack; AttackAimAssistTarget is cleared when the start-of-attack assist ends.
	TWeakObjectPtr<AActor> AttackAimGuideTarget;
	bool bAttackAimGuideActive = false;
	float AttackAimGuideRotationSpeed = 0.0f;
	float AttackAimGuideStopDistance = 0.0f;
	float AttackAimGuideMinDot = 0.0f;
	bool bGuardMovement = false;
	bool bGuardTurning = false;
	float GuardTurnDirection = 0.0f;
	float GuardTurnPlayRate = 1.0f;
	bool bMovementReferenceYawInitialized = false;
	bool bHoldingMovementReferenceYaw = false;
	bool bFixedCameraMovementFacing = false;
	bool bDroneKickRecoveryActive = false;
	float MovementReferenceYaw = 0.0f;
	/** 이동 입력에 쓰는 카메라 기준 Yaw입니다. MovementReferenceYaw를 프로필의 MovementReferenceYawRate로 따라갑니다. */
	float SmoothedMovementReferenceYaw = 0.0f;
	FVector2D HeldMovementInputDirection = FVector2D::ZeroVector;
	float AttackWallCorrectionDistance = 0.0f;
	FVector DashDirection = FVector::ZeroVector;
	// --- 실제 이동 방향만 변경 시 발행한다. HUD는 게임플레이 이동 구현을 조회하지 않는다.
	void BroadcastHUDMotion(bool bForce = false);
	void HandleHUDMotionRequest(FGameplayTag Channel, const FTerPlayerUIDashRequest& Message);
	FGameplayMessageListenerHandle HUDMotionRequest;
	FVector2D LastHUDMovement = FVector2D::ZeroVector;
	FVector2D DashLocalDirection = FVector2D::ZeroVector;
	float DashBaseSpeed = 0.0f;
	float DashSpeed = 0.0f;
	float DashDuration = 0.0f;
	float DashTimeRemaining = 0.0f;
	float DashElapsedTime = 0.0f;
	double DashAttackWindowEnd = 0.0;

	FGameplayTag MovementTag;
	FGameplayTag LocomotionTag;
	FGameplayTag RotationTag;
};
