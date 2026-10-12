#include "Player/Component/TerCharacterMovementComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Curves/CurveFloat.h"
#include "EnhancedInputComponent.h"
#include "EnhancedPlayerInput.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "Player/Data/TerMovementModifierSet.h"
#include "Player/TerPlayerTags.h"
#include "System/TerUtilLibrary.h"
#include "TerLogChannels.h"
#include "UObject/UObjectGlobals.h"

const UTerCharacterMovementProfile* UTerCharacterMovementComponent::GetLocomotionData() const
{
	return LocomotionData ? LocomotionData.Get() : GetDefault<UTerCharacterMovementProfile>();
}

void UTerCharacterMovementComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!MovementModifierSet)
	{
		UE_LOG(LogTer, Warning, TEXT("Movement modifier set is not configured on '%s'; tag-driven speed multiplier defaults to 1.0."),
			*GetNameSafe(GetOwner()));
	}
}

void UTerCharacterMovementComponent::InitializeLocomotion(UEnhancedInputComponent* InputComponent,
	const UInputAction* MoveAction, const UInputAction* WorldSpaceMoveAction, const UInputAction* SprintAction)
{
	LocomotionInputComponent = InputComponent;
	MoveInputAction = MoveAction;
	WorldSpaceMoveInputAction = WorldSpaceMoveAction;
	SprintInputAction = SprintAction;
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

FVector UTerCharacterMovementComponent::GetWorldMovementInput() const
{
	const APlayerController* Controller = CharacterOwner ? CharacterOwner->GetController<APlayerController>() : nullptr;
	const UEnhancedPlayerInput* PlayerInput = Controller ? Cast<UEnhancedPlayerInput>(Controller->PlayerInput) : nullptr;
	if (!PlayerInput)
	{
		return FVector::ZeroVector;
	}
	FVector Direction = FVector::ZeroVector;
	if (MoveInputAction)
	{
		// Value bindings update after input delegates, so read the current action value for the snapshot.
		const FVector2D Input = GetMovementInputScaleValue(PlayerInput->GetActionValue(MoveInputAction).Get<FVector2D>());
		const FRotator YawRotation(0.0, CharacterOwner->GetControlRotation().Yaw, 0.0);
		Direction += FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y) * Input.X +
			FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X) * Input.Y;
	}
	if (WorldSpaceMoveInputAction)
	{
		const FVector2D Input = PlayerInput->GetActionValue(WorldSpaceMoveInputAction).Get<FVector2D>().GetSafeNormal();
		Direction += FVector::RightVector * Input.X + FVector::ForwardVector * Input.Y;
	}
	return Direction.GetSafeNormal2D();
}

void UTerCharacterMovementComponent::SetSprintRequested(bool bRequested)
{
	LocomotionInputState.bWantsToSprint = bRequested;
	if (bRequested)
	{
		LocomotionInputState.bWantsToWalk = false;
	}
}

bool UTerCharacterMovementComponent::StartDash(const FVector& Direction, float Speed, float Duration,
	const UCurveFloat* SpeedCurve)
{
	if (!HasValidData() || !IsMovingOnGround() || bIsDashing || GetDashCharges() <= 0 ||
		Speed <= 0.0f || Duration <= 0.0f || Direction.GetSafeNormal2D().IsNearlyZero())
	{
		return false;
	}
	DashDirection = Direction.GetSafeNormal2D();
	const FRotator FacingRotation(0.0, CharacterOwner->GetActorRotation().Yaw, 0.0);
	const FVector LocalDirection = FacingRotation.UnrotateVector(DashDirection);
	DashLocalDirection = FVector2D(LocalDirection.X, LocalDirection.Y);
	DashAnimationIndex = UTerUtilLibrary::RandomIndexExcluding(GetLocomotionData()->DashAnimationCount, DashAnimationIndex);
	DashBaseSpeed = Speed;
	DashSpeedCurve = SpeedCurve;
	DashSpeed = Speed * (SpeedCurve ? SpeedCurve->GetFloatValue(0.0f) : 1.0f);
	DashDuration = Duration;
	DashTimeRemaining = Duration;
	DashStartTime = GetWorld()->GetTimeSeconds();
	bIsDashing = true;
	const float RechargeTime = GetLocomotionData()->DashRechargeTime;
	if (RechargeTime > 0.0f)
	{
		if (UsedDashCharges == 0)
		{
			DashRechargeTimeRemaining = RechargeTime;
		}
		++UsedDashCharges;
	}
	SetSprintRequested(false);
	CharacterOwner->ConsumeMovementInputVector();
	return true;
}

void UTerCharacterMovementComponent::EndDash(bool bRequestSprint)
{
	if (!bIsDashing)
	{
		return;
	}
	bIsDashing = false;
	DashTimeRemaining = 0.0f;
	DashSpeedCurve = nullptr;
	if (!bRequestSprint)
	{
		Velocity.X = 0.0;
		Velocity.Y = 0.0;
	}
	const UEnhancedInputComponent* InputComponent = LocomotionInputComponent.Get();
	const bool bSprintHeld = InputComponent && SprintInputAction &&
		InputComponent->GetBoundActionValue(SprintInputAction).Get<bool>();
	SetSprintRequested(bRequestSprint && bSprintHeld);
}

int32 UTerCharacterMovementComponent::GetDashCharges() const
{
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	return FMath::Max(0, Data->DashMaxCharges - (Data->DashRechargeTime > 0.0f ? UsedDashCharges : 0));
}

void UTerCharacterMovementComponent::UpdateDashCharges(float DeltaTime)
{
	if (UsedDashCharges == 0)
	{
		return;
	}
	const float RechargeTime = GetLocomotionData()->DashRechargeTime;
	if (RechargeTime <= 0.0f)
	{
		UsedDashCharges = 0;
		DashRechargeTimeRemaining = 0.0f;
		return;
	}
	DashRechargeTimeRemaining -= DeltaTime;
	while (UsedDashCharges > 0 && DashRechargeTimeRemaining <= 0.0f)
	{
		--UsedDashCharges;
		DashRechargeTimeRemaining += RechargeTime;
	}
	if (UsedDashCharges == 0)
	{
		DashRechargeTimeRemaining = 0.0f;
	}
}

float UTerCharacterMovementComponent::GetDashProgress() const
{
	return DashDuration > 0.0f && GetWorld() ?
		FMath::Clamp(static_cast<float>((GetWorld()->GetTimeSeconds() - DashStartTime) / DashDuration), 0.0f, 1.0f) : 0.0f;
}

float UTerCharacterMovementComponent::GetMaxSpeed() const
{
	if (bIsDashing && DashTimeRemaining > 0.0f && IsMovingOnGround())
	{
		return DashSpeed;
	}

	if (!MovementModifierSet)
	{
		return Super::GetMaxSpeed();
	}
	const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
	const float SpeedMultiplier = MovementModifierSet->CalculateSpeedMultiplier(AbilitySystem);
	return Super::GetMaxSpeed() * SpeedMultiplier;
}

bool UTerCharacterMovementComponent::ShouldBlockMovementInput() const
{
	if (!MovementModifierSet)
	{
		return false;
	}
	const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
	return MovementModifierSet->ShouldBlockMovementInput(AbilitySystem);
}

void UTerCharacterMovementComponent::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	if (!bIsDashing || !IsMovingOnGround() || DashTimeRemaining <= 0.0f)
	{
		Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);
		return;
	}
	const float Time = FMath::Min(DeltaTime, DashTimeRemaining);
	const float StartProgress = FMath::Clamp(1.0f - DashTimeRemaining / DashDuration, 0.0f, 1.0f);
	const float SampleProgress = FMath::Clamp(StartProgress + Time * 0.5f / DashDuration, 0.0f, 1.0f);
	const float SpeedMultiplier = DashSpeedCurve ? DashSpeedCurve->GetFloatValue(SampleProgress) : 1.0f;
	DashSpeed = DashBaseSpeed * SpeedMultiplier;
	Velocity = DashDirection * DashSpeed;
	Acceleration = FVector::ZeroVector;
	DashTimeRemaining -= Time;
}

void UTerCharacterMovementComponent::PhysWalking(float DeltaTime, int32 Iterations)
{
	if (!bIsDashing || DashTimeRemaining <= 0.0f || DashTimeRemaining >= DeltaTime)
	{
		Super::PhysWalking(DeltaTime, Iterations);
		return;
	}
	// Split the final frame at dash expiry to preserve dash displacement and exit velocity.
	const float DashTime = DashTimeRemaining;
	if (DashTime >= MIN_TICK_TIME)
	{
		Super::PhysWalking(DashTime, Iterations);
	}
	DashTimeRemaining = 0.0f;
	StartNewPhysics(DeltaTime - DashTime, Iterations);
}

void UTerCharacterMovementComponent::PhysicsRotation(float DeltaTime)
{
	if (!bIsDashing)
	{
		Super::PhysicsRotation(DeltaTime);
	}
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
	UpdateDashCharges(DeltaTime);
	// Keep input-dependent policy updates before Super consumes the pending input vector.
	if (LocomotionInputComponent.IsValid() && HasValidData() && !ShouldSkipUpdate(DeltaTime))
	{
		UpdateLocomotion(CharacterOwner->GetPendingMovementInputVector());
		const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
		const bool bIsCharging = AbilitySystem && AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_Charge);
		if ((bAttackRotationAllowed || bAttackRotationWindowActive || bIsCharging) && !bIsDashing)
		{
			FRotator Rotation = UpdatedComponent->GetComponentRotation();
			Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, CharacterOwner->GetControlRotation().Yaw,
				GetLocomotionData()->AttackRotationSpeed * DeltaTime);
			MoveUpdatedComponent(FVector::ZeroVector, Rotation, false);
		}
	}

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	SetStateTag(MovementTag, IsMovingOnGround() ? TerPlayerTags::State_Movement_Grounded :
		IsFalling() ? TerPlayerTags::State_Movement_InAir : FGameplayTag());
}

void UTerCharacterMovementComponent::UpdateLocomotion(const FVector& PendingInput)
{
	bUseControllerDesiredRotation = LocomotionInputState.bWantsToStrafe || LocomotionInputState.bWantsToAim || bGuardMovement;
	bOrientRotationToMovement = !bUseControllerDesiredRotation;
	const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
	if (bIsDashing || (AbilitySystem &&
		(AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_Attack) ||
		 AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_ChargeInput) ||
		 AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_Charge))))
	{
		bUseControllerDesiredRotation = false;
		bOrientRotationToMovement = false;
	}
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	RotationRate = FRotator(0.0, IsFalling() ? 200.0 : Data->NormalRotationSpeed, 0.0);

	Gait = CalculateDesiredGait(PendingInput);
	const FTerDirectionalSpeeds& Speeds = Gait == ETerLocomotionGait::Walk ? Data->WalkSpeeds :
		Gait == ETerLocomotionGait::Sprint ? Data->SprintSpeeds : Data->RunSpeeds;

	MaxWalkSpeed = CalculateDirectionalSpeed(Speeds, bUseControllerDesiredRotation);
	MaxWalkSpeedCrouched = CalculateDirectionalSpeed(Data->CrouchSpeeds, !bOrientRotationToMovement);
	MaxAcceleration = Gait == ETerLocomotionGait::Sprint ?
		FMath::GetMappedRangeValueClamped(Data->SprintAccelerationSpeedRange,
			Data->SprintAccelerationRange, Velocity.Size2D()) : Data->MaxAcceleration;
	BrakingDecelerationWalking = PendingInput.IsNearlyZero() ?
		Data->BrakingDecelerationWithoutInput : Data->BrakingDecelerationWithInput;
	GroundFriction = Gait == ETerLocomotionGait::Sprint ?
		FMath::GetMappedRangeValueClamped(Data->SprintFrictionSpeedRange,
			Data->SprintFrictionRange, Velocity.Size2D()) : Data->GroundFriction;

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
	if (bGuardMovement)
	{
		return ETerLocomotionGait::Walk;
	}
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

float UTerCharacterMovementComponent::CalculateDirectionalSpeed(const FTerDirectionalSpeeds& Speeds,
	bool bUseDirectionalSpeed) const
{
	float Direction = 0.0f;
	if (!Velocity.IsNearlyZero())
	{
		const FVector Forward = FRotationMatrix(CharacterOwner->GetActorRotation()).GetScaledAxis(EAxis::X);
		const float ForwardCosAngle = static_cast<float>(FVector::DotProduct(Forward, Velocity.GetSafeNormal2D()));
		Direction = FMath::RadiansToDegrees(FMath::Acos(ForwardCosAngle));
	}

	const UCurveFloat* StrafeSpeedMapCurve = GetLocomotionData()->StrafeSpeedMapCurve;
	const float SpeedMap = bUseDirectionalSpeed && StrafeSpeedMapCurve ?
		StrafeSpeedMapCurve->GetFloatValue(Direction) : 0.0f;
	return SpeedMap < 1.0f ?
		FMath::GetMappedRangeValueClamped(FVector2D(0.0, 1.0),
			FVector2D(Speeds.ForwardSpeed, Speeds.SideSpeed), SpeedMap) :
		FMath::GetMappedRangeValueClamped(FVector2D(1.0, 2.0),
			FVector2D(Speeds.SideSpeed, Speeds.BackwardSpeed), SpeedMap);
}
