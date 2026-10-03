#include "Player/Component/TerCharacterMovementComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Curves/CurveFloat.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/Character.h"
#include "Player/TerPlayerTags.h"
#include "UObject/ConstructorHelpers.h"

UTerCharacterMovementComponent::UTerCharacterMovementComponent()
{
	static ConstructorHelpers::FObjectFinder<UCurveFloat> StrafeSpeedCurve(
		TEXT("/Game/GASP/Blueprints/Data/Curve_StrafeSpeedMap.Curve_StrafeSpeedMap"));
	StrafeSpeedMapCurve = StrafeSpeedCurve.Object;
}

void UTerCharacterMovementComponent::InitializeLocomotion(UEnhancedInputComponent* InputComponent,
	const UInputAction* MoveAction, const UInputAction* WorldSpaceMoveAction)
{
	LocomotionInputComponent = InputComponent;
	MoveInputAction = MoveAction;
	WorldSpaceMoveInputAction = WorldSpaceMoveAction;
}

FVector2D UTerCharacterMovementComponent::GetMovementInputScaleValue(const FVector2D& Input) const
{
	const bool bFixedSpeed = MovementStickMode == ETerMovementStickMode::FixedSpeedSingleGait ||
		MovementStickMode == ETerMovementStickMode::FixedSpeedWalkRun;
	return bFixedSpeed ? Input.GetSafeNormal() : Input;
}

bool UTerCharacterMovementComponent::HasMovementInput() const
{
	const UEnhancedInputComponent* InputComponent = LocomotionInputComponent.Get();
	return InputComponent &&
		((MoveInputAction && !InputComponent->GetBoundActionValue(MoveInputAction).Get<FVector2D>().IsNearlyZero()) ||
		(WorldSpaceMoveInputAction && !InputComponent->GetBoundActionValue(WorldSpaceMoveInputAction).Get<FVector2D>().IsNearlyZero()));
}

void UTerCharacterMovementComponent::SetSprintRequested(bool bRequested)
{
	LocomotionInputState.bWantsToSprint = bRequested;
	LocomotionInputState.bWantsToWalk = false;
}

void UTerCharacterMovementComponent::ToggleWalk()
{
	if (!LocomotionInputState.bWantsToSprint)
	{
		LocomotionInputState.bWantsToWalk = !LocomotionInputState.bWantsToWalk;
	}
}

void UTerCharacterMovementComponent::ToggleStrafe()
{
	LocomotionInputState.bWantsToStrafe = !LocomotionInputState.bWantsToStrafe;
}

void UTerCharacterMovementComponent::SetAimRequested(bool bRequested)
{
	LocomotionInputState.bWantsToAim = bRequested;
}

void UTerCharacterMovementComponent::ClearStateTags()
{
	SetStateTag(MovementTag, FGameplayTag());
	SetStateTag(LocomotionTag, FGameplayTag());
	SetStateTag(RotationTag, FGameplayTag());
}

void UTerCharacterMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	// Keep input-dependent policy updates before Super consumes the pending input vector.
	if (LocomotionInputComponent.IsValid() && HasValidData() && !ShouldSkipUpdate(DeltaTime))
	{
		UpdateLocomotion(CharacterOwner->GetPendingMovementInputVector());
	}

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	SetStateTag(MovementTag, IsMovingOnGround() ? TerPlayerTags::State_Movement_Grounded :
		IsFalling() ? TerPlayerTags::State_Movement_InAir : FGameplayTag());
}

void UTerCharacterMovementComponent::UpdateLocomotion(const FVector& PendingInput)
{
	bUseControllerDesiredRotation = LocomotionInputState.bWantsToStrafe || LocomotionInputState.bWantsToAim;
	bOrientRotationToMovement = !bUseControllerDesiredRotation;
	const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
	if (AbilitySystem && AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_Attack))
	{
		bUseControllerDesiredRotation = false;
		bOrientRotationToMovement = false;
	}
	RotationRate = FRotator(0.0, IsFalling() ? 200.0 : -1.0, 0.0);

	Gait = CalculateDesiredGait(PendingInput);
	const FVector& Speeds = Gait == ETerLocomotionGait::Walk ? WalkSpeeds :
		Gait == ETerLocomotionGait::Sprint ? SprintSpeeds : RunSpeeds;

	MaxWalkSpeed = CalculateDirectionalSpeed(Speeds, bUseControllerDesiredRotation);
	MaxWalkSpeedCrouched = CalculateDirectionalSpeed(CrouchSpeeds, !bOrientRotationToMovement);
	MaxAcceleration = Gait == ETerLocomotionGait::Sprint ?
		FMath::GetMappedRangeValueClamped(FVector2D(300.0, 700.0), FVector2D(800.0, 300.0), Velocity.Size2D()) : 800.0f;
	BrakingDecelerationWalking = PendingInput.IsNearlyZero() ? 2000.0f : 500.0f;
	GroundFriction = Gait == ETerLocomotionGait::Sprint ?
		FMath::GetMappedRangeValueClamped(FVector2D(0.0, 500.0), FVector2D(5.0, 3.0), Velocity.Size2D()) : 5.0f;

	const FGameplayTag GaitTag = Gait == ETerLocomotionGait::Walk ? TerPlayerTags::State_Locomotion_Walk :
		Gait == ETerLocomotionGait::Sprint ? TerPlayerTags::State_Locomotion_Sprint : TerPlayerTags::State_Locomotion_Run;
	SetStateTag(LocomotionTag, !IsMovingOnGround() ? FGameplayTag() :
		Velocity.SizeSquared2D() < 1.0 ? TerPlayerTags::State_Locomotion_Idle : GaitTag);
	SetStateTag(RotationTag, bUseControllerDesiredRotation ?
		(LocomotionInputState.bWantsToAim ? TerPlayerTags::State_Rotation_Aim : TerPlayerTags::State_Rotation_Strafe) :
		bOrientRotationToMovement ? TerPlayerTags::State_Rotation_OrientToMovement : FGameplayTag());
}

ETerLocomotionGait UTerCharacterMovementComponent::CalculateDesiredGait(const FVector& PendingInput) const
{
	const UEnhancedInputComponent* InputComponent = LocomotionInputComponent.Get();
	const bool bSingleGait = MovementStickMode == ETerMovementStickMode::FixedSpeedSingleGait ||
		MovementStickMode == ETerMovementStickMode::VariableSpeedSingleGait;
	const bool bFullMovementInput = bSingleGait ||
		InputComponent->GetBoundActionValue(MoveInputAction).Get<FVector2D>().Size() >= AnalogWalkRunThreshold ||
		(WorldSpaceMoveInputAction &&
			InputComponent->GetBoundActionValue(WorldSpaceMoveInputAction).Get<FVector2D>().Size() >= AnalogWalkRunThreshold);

	const float InputYawDelta = FMath::Abs(FRotator::NormalizeAxis(
		CharacterOwner->GetActorRotation().Yaw - PendingInput.Rotation().Yaw));
	const bool bCanSprint = LocomotionInputState.bWantsToSprint &&
		(bOrientRotationToMovement || InputYawDelta < 50.0f);

	if (bCanSprint)
	{
		return bFullMovementInput ? ETerLocomotionGait::Sprint : ETerLocomotionGait::Run;
	}
	return !LocomotionInputState.bWantsToWalk && bFullMovementInput ?
		ETerLocomotionGait::Run : ETerLocomotionGait::Walk;
}

void UTerCharacterMovementComponent::SetStateTag(FGameplayTag& CurrentTag, const FGameplayTag& NewTag)
{
	if (CurrentTag == NewTag)
	{
		return;
	}
	UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
	if (!AbilitySystem)
	{
		return;
	}
	// Remove before add so parent-tag listeners observe every transition.
	if (CurrentTag.IsValid())
	{
		AbilitySystem->RemoveLooseGameplayTag(CurrentTag);
	}
	if (NewTag.IsValid())
	{
		AbilitySystem->AddLooseGameplayTag(NewTag);
	}
	CurrentTag = NewTag;
}

float UTerCharacterMovementComponent::CalculateDirectionalSpeed(const FVector& Speeds, bool bUseDirectionalSpeed) const
{
	float Direction = 0.0f;
	if (!Velocity.IsNearlyZero())
	{
		const FVector Forward = FRotationMatrix(CharacterOwner->GetActorRotation()).GetScaledAxis(EAxis::X);
		const float ForwardCosAngle = static_cast<float>(FVector::DotProduct(Forward, Velocity.GetSafeNormal2D()));
		Direction = FMath::RadiansToDegrees(FMath::Acos(ForwardCosAngle));
	}

	const float SpeedMap = bUseDirectionalSpeed && StrafeSpeedMapCurve ?
		StrafeSpeedMapCurve->GetFloatValue(Direction) : 0.0f;
	return SpeedMap < 1.0f ?
		FMath::GetMappedRangeValueClamped(FVector2D(0.0, 1.0), FVector2D(Speeds.X, Speeds.Y), SpeedMap) :
		FMath::GetMappedRangeValueClamped(FVector2D(1.0, 2.0), FVector2D(Speeds.Y, Speeds.Z), SpeedMap);
}
