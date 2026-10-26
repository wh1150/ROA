#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Character/TerCharacter.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "EnhancedInputComponent.h"
#include "EnhancedPlayerInput.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Player/Component/TerLockOnComponent.h"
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
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	JumpZVelocity = Data->JumpZVelocity;
	GravityScale = Data->GravityScale;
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

float UTerCharacterMovementComponent::GetMovementReferenceYaw() const
{
	return bMovementReferenceYawInitialized
		? SmoothedMovementReferenceYaw
		: (CharacterOwner ? CharacterOwner->GetControlRotation().Yaw : 0.0f);
}

bool UTerCharacterMovementComponent::GetLockOnFacingYaw(float& OutYaw) const
{
	const UTerLockOnComponent* LockOn = CharacterOwner->FindComponentByClass<UTerLockOnComponent>();
	FVector TargetLocation;
	if (LockOn && LockOn->GetLockOnTargetLocation(TargetLocation))
	{
		const FVector TargetDirection = (TargetLocation - CharacterOwner->GetActorLocation()).GetSafeNormal2D();
		if (!TargetDirection.IsNearlyZero())
		{
			OutYaw = TargetDirection.Rotation().Yaw;
			return true;
		}
	}
	return false;
}

float UTerCharacterMovementComponent::GetAttackRotationYaw() const
{
	// Lock-on takes priority over movement input; neutral unlocked attacks keep the current facing.
	float LockOnYaw;
	if (GetLockOnFacingYaw(LockOnYaw))
	{
		return LockOnYaw;
	}
	const FVector MovementDirection = GetWorldMovementInput();
	if (!MovementDirection.IsNearlyZero())
	{
		return MovementDirection.Rotation().Yaw;
	}
	return CharacterOwner->GetActorRotation().Yaw;
}

void UTerCharacterMovementComponent::UpdateSmoothedMovementReferenceYaw(float DeltaTime)
{
	if (!bMovementReferenceYawInitialized)
	{
		return;
	}
	// 멈춰 있을 때는 즉시 맞추고, 이동 중에만 회전 속도를 제한합니다.
	const float YawRate = GetLocomotionData()->MovementReferenceYawRate;
	SmoothedMovementReferenceYaw = YawRate > 0.0f && HasMovementInput()
		? FRotator::NormalizeAxis(FMath::FixedTurn(SmoothedMovementReferenceYaw, MovementReferenceYaw, YawRate * DeltaTime))
		: MovementReferenceYaw;
}

void UTerCharacterMovementComponent::UpdateMovementReferenceYaw(float ControlYaw, bool bPreserveWhileInputHeld)
{
	const float NormalizedYaw = FRotator::NormalizeAxis(ControlYaw);
	if (!bMovementReferenceYawInitialized)
	{
		bMovementReferenceYawInitialized = true;
		MovementReferenceYaw = NormalizedYaw;
		SmoothedMovementReferenceYaw = NormalizedYaw;
		return;
	}

	if (!HasMovementInput())
	{
		bHoldingMovementReferenceYaw = false;
		HeldMovementInputDirection = FVector2D::ZeroVector;
		MovementReferenceYaw = NormalizedYaw;
		return;
	}

	if (bHoldingMovementReferenceYaw)
	{
		const UEnhancedInputComponent* InputComponent = LocomotionInputComponent.Get();
		const FVector2D CurrentInputDirection = InputComponent && MoveInputAction
			? InputComponent->GetBoundActionValue(MoveInputAction).Get<FVector2D>().GetSafeNormal()
			: FVector2D::ZeroVector;
		if (!HeldMovementInputDirection.IsNearlyZero() && !CurrentInputDirection.IsNearlyZero())
		{
			const float InputDirectionAngle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(
				FVector2D::DotProduct(HeldMovementInputDirection, CurrentInputDirection), -1.0f, 1.0f)));
			if (InputDirectionAngle > GetLocomotionData()->MovementReferenceYawReleaseAngle)
			{
				bHoldingMovementReferenceYaw = false;
				HeldMovementInputDirection = CurrentInputDirection;
				MovementReferenceYaw = NormalizedYaw;
			}
		}
		return;
	}

	const float YawDelta = FMath::Abs(FMath::FindDeltaAngleDegrees(MovementReferenceYaw, NormalizedYaw));
	if (bPreserveWhileInputHeld && HeldMovementInputDirection.IsNearlyZero() && YawDelta > 0.1f)
	{
		bHoldingMovementReferenceYaw = true;
		const UEnhancedInputComponent* InputComponent = LocomotionInputComponent.Get();
		HeldMovementInputDirection = InputComponent && MoveInputAction
			? InputComponent->GetBoundActionValue(MoveInputAction).Get<FVector2D>().GetSafeNormal()
			: FVector2D::ZeroVector;
		return;
	}

	MovementReferenceYaw = NormalizedYaw;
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
		const FRotator YawRotation(0.0, GetMovementReferenceYaw(), 0.0);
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
	if (bRequested)
	{
		const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
		bRequested = !AbilitySystem || !AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_UseItem);
	}
	LocomotionInputState.bWantsToSprint = bRequested;
	if (bRequested)
	{
		LocomotionInputState.bWantsToWalk = false;
	}
}

bool UTerCharacterMovementComponent::IsSprintInputHeld() const
{
	const UEnhancedInputComponent* InputComponent = LocomotionInputComponent.Get();
	return InputComponent && SprintInputAction &&
		InputComponent->GetBoundActionValue(SprintInputAction).Get<bool>();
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
	// Snapshot only at dash start: changing gear cannot stretch the active dash or its invulnerability window.
	const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
	const float DistanceMultiplier = AbilitySystem && AbilitySystem->HasAttributeSetForAttribute(
		UTerPlayerAttributeSet::GetDashDistanceMultiplierAttribute())
		? AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetDashDistanceMultiplierAttribute()) : 1.0f;
	DashBaseSpeed = Speed * DistanceMultiplier;
	DashSpeedCurve = SpeedCurve;
	DashSpeed = DashBaseSpeed * (SpeedCurve ? SpeedCurve->GetFloatValue(0.0f) : 1.0f);
	DashDuration = Duration;
	DashTimeRemaining = Duration;
	DashElapsedTime = 0.0f;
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
	FGameplayEventData Event;
	Event.Instigator = CharacterOwner;
	Event.EventMagnitude = GetDashCharges();
	UTerPlayerEventLibrary::SendPlayerGameplayEvent(CharacterOwner, TerPlayerEventTags::Dash_Started, Event);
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
	SetSprintRequested(bRequestSprint && IsSprintInputHeld());
}

int32 UTerCharacterMovementComponent::GetDashCharges() const
{
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
	const float Bonus = AbilitySystem && AbilitySystem->HasAttributeSetForAttribute(
		UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute())
		? AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute()) : 0.0f;
	// Keep spent charges and the running recharge timer, including when the new maximum is below spent charges.
	const int64 Maximum = FMath::Clamp<int64>(static_cast<int64>(Data->DashMaxCharges) + FMath::FloorToInt(Bonus), 0, MAX_int32);
	return static_cast<int32>(FMath::Max<int64>(0, Maximum - (Data->DashRechargeTime > 0.0f ? UsedDashCharges : 0)));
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
	return DashDuration > 0.0f ? FMath::Clamp(DashElapsedTime / DashDuration, 0.0f, 1.0f) : 0.0f;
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
	const ATerCharacter* Character = Cast<ATerCharacter>(CharacterOwner);
	const UTerPlayerCombatComponent* Combat = Character ? Character->GetPlayerCombatComponent() : nullptr;
	if (Combat && Combat->IsHeavyReacting())
	{
		return;
	}
	if (!bIsDashing)
	{
		float LockOnYaw;
		if (HasValidData() && (CharacterOwner->GetController() || bRunPhysicsWithNoController) &&
			bUseControllerDesiredRotation && !bOrientRotationToMovement && GetLockOnFacingYaw(LockOnYaw))
		{
			FRotator Rotation = UpdatedComponent->GetComponentRotation();
			Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, LockOnYaw, GetDeltaRotation(DeltaTime).Yaw);
			MoveUpdatedComponent(FVector::ZeroVector, Rotation, false);
			return;
		}
		Super::PhysicsRotation(DeltaTime);
	}
}

void UTerCharacterMovementComponent::OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation,
	const FVector& OldVelocity)
{
	Super::OnMovementUpdated(DeltaSeconds, OldLocation, OldVelocity);
	CorrectAttackWallPenetration(DeltaSeconds, OldLocation);
}

void UTerCharacterMovementComponent::CorrectAttackWallPenetration(float DeltaSeconds, const FVector& OldLocation)
{
	if (!bEnableAttackWallCorrection || !HasValidData() || DeltaSeconds <= 0.0f ||
		AttackWallProbeRadius <= 0.0f || AttackWallCorrectionSpeed <= 0.0f || AttackWallMaxCorrectionDistance <= 0.0f)
	{
		AttackWallCorrectionDistance = 0.0f;
		return;
	}
	const USkeletalMeshComponent* Mesh = CharacterOwner->GetMesh();
	const UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
	if (!Mesh || !Capsule || AttackWallProbeBones.IsEmpty())
	{
		return;
	}
	const FVector Forward = CharacterOwner->GetActorForwardVector().GetSafeNormal2D();
	const FVector Location = UpdatedComponent->GetComponentLocation();
	// Child transforms can still be deferred inside OnMovementUpdated.
	const USceneComponent* MeshParent = Mesh->GetAttachParent();
	const FTransform MeshTransform = MeshParent
		? Mesh->GetRelativeTransform() * MeshParent->GetSocketTransform(Mesh->GetAttachSocketName())
		: Mesh->GetComponentTransform();
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerAttackWallCorrection), false, CharacterOwner);
	FCollisionObjectQueryParams ObjectParams;
	for (const TEnumAsByte<EObjectTypeQuery> ObjectType : AttackWallObjectTypes)
	{
		const ECollisionChannel Channel = UEngineTypes::ConvertToCollisionChannel(ObjectType);
		if (FCollisionObjectQueryParams::IsValidObjectQuery(Channel))
		{
			ObjectParams.AddObjectTypesToQuery(Channel);
		}
	}
	if (!ObjectParams.IsValid())
	{
		return;
	}
	const FCollisionShape Shape = FCollisionShape::MakeSphere(AttackWallProbeRadius);
	float RequiredDistance = 0.0f;
	for (const FName Bone : AttackWallProbeBones)
	{
		if (Mesh->GetBoneIndex(Bone) == INDEX_NONE)
		{
			continue;
		}
		const FVector BoneLocation = MeshTransform.TransformPosition(
			Mesh->GetBoneLocation(Bone, EBoneSpaces::ComponentSpace));
		const float ForwardExtent = FMath::Max(0.0f, static_cast<float>(
			FVector::DotProduct(BoneLocation - Location, Forward)));
		const FVector Start = BoneLocation - Forward * ForwardExtent;
		const float ProbeLength = ForwardExtent + AttackWallClearance;
		TArray<FHitResult> Hits;
		GetWorld()->SweepMultiByObjectType(Hits, Start, Start + Forward * ProbeLength,
			FQuat::Identity, ObjectParams, Shape, QueryParams);
		for (const FHitResult& Hit : Hits)
		{
			const UPrimitiveComponent* Component = Hit.GetComponent();
			if (!Component || Hit.bStartPenetrating || FVector::DotProduct(Hit.ImpactNormal, Forward) >= -0.1f ||
				Component->GetCollisionResponseToChannel(Capsule->GetCollisionObjectType()) != ECR_Block ||
				Capsule->GetCollisionResponseToChannel(Component->GetCollisionObjectType()) != ECR_Block)
			{
				continue;
			}
			RequiredDistance = FMath::Max(RequiredDistance, ProbeLength * (1.0f - Hit.Time));
		}
	}
	if (RequiredDistance <= UE_SMALL_NUMBER)
	{
		AttackWallCorrectionDistance = 0.0f;
		return;
	}
	if (AttackWallCorrectionDistance >= AttackWallMaxCorrectionDistance)
	{
		return;
	}
	// Undo this frame's forward travel before spending the backward correction budget.
	const float ForwardTravel = FMath::Max(0.0f, static_cast<float>(
		FVector::DotProduct(Location - OldLocation, Forward)));
	const float RemainingDistance = AttackWallMaxCorrectionDistance - AttackWallCorrectionDistance;
	const float Correction = FMath::Min(RequiredDistance,
		ForwardTravel + FMath::Min(AttackWallCorrectionSpeed * DeltaSeconds, RemainingDistance));
	FHitResult MoveHit;
	SafeMoveUpdatedComponent(-Forward * Correction, UpdatedComponent->GetComponentQuat(), true, MoveHit);
	const float MovedDistance = FMath::Max(0.0f, static_cast<float>(
		FVector::DotProduct(Location - UpdatedComponent->GetComponentLocation(), Forward)));
	AttackWallCorrectionDistance += FMath::Max(0.0f, MovedDistance - ForwardTravel);
	bForceNextFloorCheck = true;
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
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	JumpZVelocity = Data->JumpZVelocity;
	GravityScale = Data->GravityScale;
	if (bIsDashing)
	{
		DashElapsedTime += DeltaTime;
	}
	UpdateDashCharges(DeltaTime);
	UpdateSmoothedMovementReferenceYaw(DeltaTime);
	// Keep input-dependent policy updates before Super consumes the pending input vector.
	if (LocomotionInputComponent.IsValid() && HasValidData() && !ShouldSkipUpdate(DeltaTime))
	{
		UpdateLocomotion(CharacterOwner->GetPendingMovementInputVector());
		const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
		const bool bIsCharging = AbilitySystem &&
			(AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_ChargeInput) ||
			 AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_Charge));
		if ((bAttackRotationAllowed || bAttackRotationWindowActive) && !bIsCharging && !bIsDashing)
		{
			FRotator Rotation = UpdatedComponent->GetComponentRotation();
			Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, GetAttackRotationYaw(),
				GetLocomotionData()->AttackRotationSpeed * DeltaTime);
			MoveUpdatedComponent(FVector::ZeroVector, Rotation, false);
		}
	}

	UpdateAnimSpeedMatch(DeltaTime);

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bIsDashing && DashElapsedTime >= DashDuration)
	{
		OnDashFinished.Broadcast();
	}

	SetStateTag(MovementTag, IsMovingOnGround() ? TerPlayerTags::State_Movement_Grounded :
		IsFalling() ? TerPlayerTags::State_Movement_InAir : FGameplayTag());
}

void UTerCharacterMovementComponent::UpdateLocomotion(const FVector& PendingInput)
{
	const UTerLockOnComponent* LockOn = CharacterOwner->FindComponentByClass<UTerLockOnComponent>();
	const bool bLockedOn = LockOn && LockOn->IsLockedOn();
	const bool bLockOnSprint = bLockedOn && LocomotionInputState.bWantsToSprint && !bGuardMovement;
	bUseControllerDesiredRotation = !bLockOnSprint && (bLockedOn || (!bFixedCameraMovementFacing &&
		(LocomotionInputState.bWantsToStrafe || LocomotionInputState.bWantsToAim || bGuardMovement)));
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

	if (bIsDashing)
	{
		AnimSpeedMatchTarget = FTerAnimSpeedMatch();
	}
	else
	{
		const bool bCrouched = CharacterOwner->bIsCrouched;
		const FTerDirectionalSpeeds& AnimSpeeds = bCrouched ? Data->CrouchAnimSpeeds :
			Gait == ETerLocomotionGait::Walk ? Data->WalkAnimSpeeds :
			Gait == ETerLocomotionGait::Sprint ? Data->SprintAnimSpeeds : Data->RunAnimSpeeds;
		const float AnimSpeed = CalculateDirectionalSpeed(AnimSpeeds,
			bCrouched ? !bOrientRotationToMovement : bUseControllerDesiredRotation);
		AnimSpeedMatchTarget = Data->CalculateAnimSpeedMatch(GetMaxSpeed(), AnimSpeed);
	}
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

float UTerCharacterMovementComponent::GetMovingLookYawScale() const
{
	if (!CharacterOwner || !IsMovingOnGround() || bIsDashing || bFixedCameraMovementFacing ||
		LocomotionInputState.bWantsToAim)
	{
		return 1.0f;
	}
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	const float RunSpeed = Data->RunSpeeds.ForwardSpeed;
	if (RunSpeed <= UE_KINDA_SMALL_NUMBER)
	{
		return 1.0f;
	}
	const float MoveAlpha = FMath::Clamp(static_cast<float>(Velocity.Size2D()) / RunSpeed, 0.0f, 1.0f);
	return FMath::Lerp(1.0f, Data->MovingLookYawScale, MoveAlpha);
}

void UTerCharacterMovementComponent::UpdateAnimSpeedMatch(float DeltaTime)
{
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	const float InterpSpeed = Data->AnimSpeedMatchInterpSpeed;
	const float SpeedRatio = FMath::FInterpTo(AnimSpeedMatch.SpeedRatio, AnimSpeedMatchTarget.SpeedRatio,
		DeltaTime, InterpSpeed);
	const float StrideScale = FMath::FInterpTo(AnimSpeedMatch.StrideScale, AnimSpeedMatchTarget.StrideScale,
		DeltaTime, InterpSpeed);
	AnimSpeedMatch = FTerAnimSpeedMatch(SpeedRatio, StrideScale, Data->MaxPlayRateMultiplier);

	// Stride Warping은 애니메이션이 실행되는 메시의 컴포넌트 공간 방향을 사용합니다. 정지 중에는 마지막 방향을 유지합니다.
	const USkeletalMeshComponent* AnimMesh = CharacterOwner ? CharacterOwner->GetMesh() : nullptr;
	const FVector PlanarVelocity(Velocity.X, Velocity.Y, 0.0);
	if (AnimMesh && PlanarVelocity.SizeSquared() > FMath::Square(10.0))
	{
		const FVector LocalDirection = AnimMesh->GetComponentTransform().InverseTransformVectorNoScale(PlanarVelocity);
		AnimStrideDirection = FVector(LocalDirection.X, LocalDirection.Y, 0.0).GetSafeNormal(UE_SMALL_NUMBER, AnimStrideDirection);
	}
	AnimSpeedMatch.StrideDirection = AnimStrideDirection;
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
