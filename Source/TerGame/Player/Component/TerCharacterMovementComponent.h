#pragma once

#include "Character/Movement/TerGroundingCharacterMovementComponent.h"
#include "GameplayTagContainer.h"
#include "TerCharacterMovementComponent.generated.h"

class UCurveFloat;
class UEnhancedInputComponent;
class UInputAction;
class UTerCharacterMovementProfile;
class UTerMovementModifierSet;
struct FTerDirectionalSpeeds;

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
	bool bWantsToStrafe = true;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Locomotion")
	bool bWantsToAim = false;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Locomotion")
	bool bWantsToCrouch = false;
};

/** Applies the GASP locomotion policy before CharacterMovement consumes input. */
UCLASS()
class TERGAME_API UTerCharacterMovementComponent : public UTerGroundingCharacterMovementComponent
{
	GENERATED_BODY()

public:
	void InitializeLocomotion(UEnhancedInputComponent* InputComponent, const UInputAction* MoveAction,
		const UInputAction* WorldSpaceMoveAction, const UInputAction* SprintAction);

	UFUNCTION(BlueprintPure, Category="Ter|Locomotion")
	const UTerCharacterMovementProfile* GetLocomotionData() const;

	FVector2D GetMovementInputScaleValue(const FVector2D& Input) const;
	bool HasMovementInput() const;
	FVector GetWorldMovementInput() const;
	void SetSprintRequested(bool bRequested);
	void ToggleWalk();
	void ToggleStrafe();
	void SetAimRequested(bool bRequested);
	void BeginAttackRotation() { bAttackRotationAllowed = true; }
	void EndAttackRotation() { bAttackRotationAllowed = false; }
	void BeginAttackRotationWindow() { bAttackRotationWindowActive = true; }
	void EndAttackRotationWindow() { bAttackRotationWindowActive = false; }
	/** Guard forces the walk gait and faces the control rotation (lock-on target or camera). */
	void SetGuardMovement(bool bEnabled) { bGuardMovement = bEnabled; }

	/** True while guarding (including guard stun); the AnimBP uses it for the shared guard blend space. */
	UFUNCTION(BlueprintPure, Category="Ter|Locomotion", meta=(BlueprintThreadSafe))
	bool IsGuardMovement() const { return bGuardMovement; }
	bool StartDash(const FVector& Direction, float Speed, float Duration, const UCurveFloat* SpeedCurve);
	void EndDash(bool bRequestSprint);

	UFUNCTION(BlueprintPure, Category="Ter|Dash")
	bool IsDashing() const { return bIsDashing; }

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

	UFUNCTION(BlueprintPure, Category="Ter|Dash")
	float GetDashRechargeTimeRemaining() const { return DashRechargeTimeRemaining; }

	virtual float GetMaxSpeed() const override;

	UFUNCTION(BlueprintPure, Category="Ter|Locomotion")
	bool ShouldBlockMovementInput() const;

	UFUNCTION(BlueprintPure, Category="Ter|Locomotion")
	ETerLocomotionGait GetLocomotionGait() const { return Gait; }

	UFUNCTION(BlueprintPure, Category="Ter|Locomotion")
	FTerLocomotionInputState GetLocomotionInputState() const { return LocomotionInputState; }

	UFUNCTION(BlueprintCallable, Category="Ter|Locomotion")
	void SetLocomotionInputState(const FTerLocomotionInputState& InputState) { LocomotionInputState = InputState; }

	/** Removes the movement, locomotion and rotation state tags this component added to the ASC. */
	void ClearStateTags();

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;
	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;
	virtual void PhysWalking(float DeltaTime, int32 Iterations) override;
	virtual void PhysicsRotation(float DeltaTime) override;

private:
	void UpdateDashCharges(float DeltaTime);
	void UpdateLocomotion(const FVector& PendingInput);
	ETerLocomotionGait CalculateDesiredGait(const FVector& PendingInput) const;
	float CalculateDirectionalSpeed(const FTerDirectionalSpeeds& Speeds, bool bUseDirectionalSpeed) const;
	void SetStateTag(FGameplayTag& CurrentTag, const FGameplayTag& NewTag);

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
	float DashRechargeTimeRemaining = 0.0f;
	bool bAttackRotationAllowed = false;
	bool bAttackRotationWindowActive = false;
	bool bGuardMovement = false;
	FVector DashDirection = FVector::ZeroVector;
	FVector2D DashLocalDirection = FVector2D::ZeroVector;
	float DashBaseSpeed = 0.0f;
	float DashSpeed = 0.0f;
	float DashDuration = 0.0f;
	float DashTimeRemaining = 0.0f;
	double DashStartTime = 0.0;

	FGameplayTag MovementTag;
	FGameplayTag LocomotionTag;
	FGameplayTag RotationTag;
};
