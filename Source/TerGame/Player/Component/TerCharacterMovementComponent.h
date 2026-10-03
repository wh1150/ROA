#pragma once

#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayTagContainer.h"
#include "TerCharacterMovementComponent.generated.h"

class UCurveFloat;
class UEnhancedInputComponent;
class UInputAction;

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
class TERGAME_API UTerCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UTerCharacterMovementComponent();

	void InitializeLocomotion(UEnhancedInputComponent* InputComponent, const UInputAction* MoveAction,
		const UInputAction* WorldSpaceMoveAction);

	FVector2D GetMovementInputScaleValue(const FVector2D& Input) const;
	bool HasMovementInput() const;
	void SetSprintRequested(bool bRequested);
	void ToggleWalk();
	void ToggleStrafe();
	void SetAimRequested(bool bRequested);

	UFUNCTION(BlueprintPure, Category="Ter|Locomotion")
	ETerLocomotionGait GetLocomotionGait() const { return Gait; }

	UFUNCTION(BlueprintPure, Category="Ter|Locomotion")
	FTerLocomotionInputState GetLocomotionInputState() const { return LocomotionInputState; }

	UFUNCTION(BlueprintCallable, Category="Ter|Locomotion")
	void SetLocomotionInputState(const FTerLocomotionInputState& InputState) { LocomotionInputState = InputState; }

	/** Removes the movement, locomotion and rotation state tags this component added to the ASC. */
	void ClearStateTags();

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	void UpdateLocomotion(const FVector& PendingInput);
	ETerLocomotionGait CalculateDesiredGait(const FVector& PendingInput) const;
	float CalculateDirectionalSpeed(const FVector& Speeds, bool bUseDirectionalSpeed) const;
	void SetStateTag(FGameplayTag& CurrentTag, const FGameplayTag& NewTag);

	UPROPERTY(EditAnywhere, Category="Ter|Locomotion")
	FVector WalkSpeeds = FVector(200.0, 180.0, 150.0);

	UPROPERTY(EditAnywhere, Category="Ter|Locomotion")
	FVector RunSpeeds = FVector(500.0, 350.0, 300.0);

	UPROPERTY(EditAnywhere, Category="Ter|Locomotion")
	FVector SprintSpeeds = FVector(700.0, 700.0, 700.0);

	UPROPERTY(EditAnywhere, Category="Ter|Locomotion")
	FVector CrouchSpeeds = FVector(225.0, 200.0, 180.0);

	UPROPERTY(EditDefaultsOnly, Category="Ter|Locomotion")
	TObjectPtr<UCurveFloat> StrafeSpeedMapCurve;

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

	TWeakObjectPtr<UEnhancedInputComponent> LocomotionInputComponent;

	FGameplayTag MovementTag;
	FGameplayTag LocomotionTag;
	FGameplayTag RotationTag;
};
