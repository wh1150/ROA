#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/Abilities/TerGameplayAbility_Dash.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/TrajectoryTypes.h"
#include "Character/TerCharacter.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "EnhancedInputComponent.h"
#include "EnhancedPlayerInput.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PhysicsVolume.h"
#include "Physics/TerPhysics.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Player/Component/TerLockOnTarget.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "Player/Data/TerMovementModifierSet.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerUIMessages.h"
#include "System/TerUtilLibrary.h"
#include "TerLogChannels.h"
#include "UObject/UObjectGlobals.h"

#if !UE_BUILD_SHIPPING
#include "Player/Component/TerPlayerDebugComponent.h"
#endif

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
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		HUDMotionRequest = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::UI_HUD_Motion_Request, this, &ThisClass::HandleHUDMotionRequest);
	}
	if (!MovementModifierSet)
	{
		UE_LOG(LogTer, Warning, TEXT("Movement modifier set is not configured on '%s'; tag-driven speed multiplier defaults to 1.0."),
			*GetNameSafe(GetOwner()));
	}
}

bool UTerCharacterMovementComponent::CanStartJumpAttack() const
{
	float Height;
	return IsFalling() && GetJumpAttackHeight(Height) && Height >= FMath::Max(0.0f, GetLocomotionData()->JumpAttackMinHeight);
}

bool UTerCharacterMovementComponent::GetJumpAttackGroundHit(const FVector& CapsuleLocation, FHitResult& OutHit) const
{
	if (!HasValidData() || !GetWorld())
	{
		return false;
	}
	const UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
	const FVector Start = CapsuleLocation - FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight();
	const float TraceDistance = FMath::Max(1.0f, GetLocomotionData()->JumpAttackGroundTraceDistance);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerJumpAttackHeight), false, CharacterOwner);
	FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	Responses.CollisionResponse.SetResponse(TerObjectType::Player, ECR_Ignore);
	Responses.CollisionResponse.SetResponse(TerObjectType::Enemy, ECR_Ignore);
	return GetWorld()->LineTraceSingleByChannel(OutHit, Start, Start - FVector::UpVector * TraceDistance,
		Capsule->GetCollisionObjectType(), Params, Responses);
}

bool UTerCharacterMovementComponent::GetJumpAttackHeight(float& OutHeight) const
{
	OutHeight = 0.0f;
	FHitResult Hit;
	if (!UpdatedComponent || !GetJumpAttackGroundHit(UpdatedComponent->GetComponentLocation(), Hit))
	{
		return false;
	}
	OutHeight = Hit.Distance;
	return true;
}

float UTerCharacterMovementComponent::GetJumpAttackTravelledDistance() const
{
	return (bJumpAttacking || bJumpAttackLandingSliding) && UpdatedComponent
		? FMath::Max(0.0, FVector::DotProduct(UpdatedComponent->GetComponentLocation() - JumpAttackStartLocation,
			bJumpAttacking ? JumpAttackForwardDirection : JumpAttackLandingSlideDirection))
		: JumpAttackTravelledDistance;
}

void UTerCharacterMovementComponent::BeginJumpAttack(UAnimMontage* Montage)
{
	StopJumpAttackLandingSlide();
	bJumpAttacking = true;
	bJumpAttackDescending = false;
	bJumpAttackForwardBlocked = false;
	JumpAttackStartLocation = UpdatedComponent->GetComponentLocation();
	GetJumpAttackHeight(JumpAttackStartHeight);
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	JumpAttackTargetDistance = FMath::Max(0.0f, static_cast<float>(FMath::GetMappedRangeValueClamped(
		Data->JumpAttackForwardHeightRange, Data->JumpAttackForwardDistanceRange, JumpAttackStartHeight)));
	JumpAttackLandingSlideDistance = FMath::Clamp(Data->JumpAttackLandingSlideDistance, 0.0f, JumpAttackTargetDistance);
	JumpAttackTravelledDistance = 0.0f;
	JumpAttackForwardSpeed = 0.0f;
	JumpAttackForwardTimeRemaining = 0.0f;
	CharacterOwner->StopJumping();
	StopMovementImmediately();
	JumpAttackForwardDirection = CharacterOwner->GetActorForwardVector().GetSafeNormal2D();
	JumpAttackMontage = Montage;
	JumpAttackRiseStartZ = UpdatedComponent->GetComponentLocation().Z;
	Montage->GetSectionStartAndEndTime(Montage->GetSectionIndex(TEXT("Start")),
		JumpAttackRiseStartTime, JumpAttackRiseEndTime);
}

void UTerCharacterMovementComponent::StartJumpAttackDescent()
{
	if (bJumpAttackDescending)
	{
		return;
	}
	bJumpAttackDescending = true;
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	const FVector Location = UpdatedComponent->GetComponentLocation();
	float DropHeight = JumpAttackStartHeight + Location.Z - JumpAttackRiseStartZ;
	FHitResult GroundHit;
	const float AirDistance = JumpAttackTargetDistance - JumpAttackLandingSlideDistance;
	if (GetJumpAttackGroundHit(Location + JumpAttackForwardDirection * AirDistance, GroundHit))
	{
		DropHeight = GroundHit.Distance;
	}
	DropHeight = FMath::Max(1.0f, DropHeight);
	const float DownwardAcceleration = FMath::Max(1.0f, Data->JumpAttackDownwardAcceleration);
	const float MaxDownwardSpeed = FMath::Max(1.0f, FMath::Min(Data->JumpAttackMaxDownwardSpeed, GetPhysicsVolume()->TerminalVelocity));
	const float TimeToMaxSpeed = MaxDownwardSpeed / DownwardAcceleration;
	const float AccelerationDistance = 0.5f * DownwardAcceleration * FMath::Square(TimeToMaxSpeed);
	const float FallTime = DropHeight <= AccelerationDistance
		? FMath::Sqrt(2.0f * DropHeight / DownwardAcceleration)
		: TimeToMaxSpeed + (DropHeight - AccelerationDistance) / MaxDownwardSpeed;
	JumpAttackForwardSpeed = AirDistance / FallTime;
	JumpAttackForwardTimeRemaining = FallTime;
}

void UTerCharacterMovementComponent::EndJumpAttack(bool bLanded)
{
	if (!bJumpAttacking)
	{
		return;
	}
	JumpAttackTravelledDistance = GetJumpAttackTravelledDistance();
	JumpAttackLandingSlideDistance = FMath::Min(JumpAttackLandingSlideDistance,
		FMath::Max(0.0f, JumpAttackTargetDistance - JumpAttackTravelledDistance));
	if (bLanded && !bJumpAttackForwardBlocked && JumpAttackLandingSlideDistance > UE_KINDA_SMALL_NUMBER)
	{
		const float ConfiguredDuration = GetLocomotionData()->JumpAttackLandingSlideDuration;
		JumpAttackLandingSlideDuration = ConfiguredDuration > 0.0f ? ConfiguredDuration
			: (JumpAttackForwardSpeed > UE_KINDA_SMALL_NUMBER ? 2.0f * JumpAttackLandingSlideDistance / JumpAttackForwardSpeed : 0.15f);
		JumpAttackLandingSlideDuration = FMath::Max(0.01f, JumpAttackLandingSlideDuration);
		JumpAttackLandingSlideElapsed = 0.0f;
		JumpAttackLandingSlideDirection = JumpAttackForwardDirection;
		bJumpAttackLandingSliding = true;
		if (UTerPlayerCombatComponent* Combat = CharacterOwner->FindComponentByClass<UTerPlayerCombatComponent>())
		{
			JumpAttackLandingSlideCombat = Combat;
			Combat->SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::LandingSlide, true);
		}
	}
	bJumpAttacking = false;
	bJumpAttackDescending = false;
	JumpAttackForwardDirection = FVector::ZeroVector;
	JumpAttackMontage.Reset();
}

void UTerCharacterMovementComponent::StopJumpAttackLandingSlide()
{
	if (!bJumpAttackLandingSliding)
	{
		return;
	}
	JumpAttackTravelledDistance = GetJumpAttackTravelledDistance();
	bJumpAttackLandingSliding = false;
	Velocity.X = 0.0;
	Velocity.Y = 0.0;
	if (UTerPlayerCombatComponent* Combat = JumpAttackLandingSlideCombat.Get())
	{
		Combat->SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::LandingSlide, false);
	}
	JumpAttackLandingSlideCombat.Reset();
}

float UTerCharacterMovementComponent::GetGravityZ() const
{
	return bJumpAttacking && bJumpAttackDescending
		? -FMath::Max(1.0f, GetLocomotionData()->JumpAttackDownwardAcceleration) : Super::GetGravityZ();
}

FVector UTerCharacterMovementComponent::NewFallVelocity(const FVector& InitialVelocity, const FVector& Gravity, float DeltaTime) const
{
	FVector FallVelocity = Super::NewFallVelocity(InitialVelocity, Gravity, DeltaTime);
	if (bJumpAttacking && bJumpAttackDescending)
	{
		const UTerCharacterMovementProfile* Data = GetLocomotionData();
		FallVelocity.X = 0.0;
		FallVelocity.Y = 0.0;
		const FVector::FReal MaxDownwardSpeed = FMath::Max(1.0f, Data->JumpAttackMaxDownwardSpeed);
		FallVelocity.Z = FMath::Max(FallVelocity.Z, -MaxDownwardSpeed);
	}
	return FallVelocity;
}

void UTerCharacterMovementComponent::PhysFalling(float DeltaTime, int32 Iterations)
{
	StopJumpAttackLandingSlide();
	if (bJumpAttacking)
	{
		Acceleration = FVector::ZeroVector;
		if (!bJumpAttackDescending)
		{
			Velocity = FVector::ZeroVector;
			const UAnimInstance* AnimInstance = CharacterOwner->GetMesh()->GetAnimInstance();
			const FAnimMontageInstance* Instance = AnimInstance
				? AnimInstance->GetActiveInstanceForMontage(JumpAttackMontage.Get()) : nullptr;
			if (Instance && JumpAttackRiseEndTime > JumpAttackRiseStartTime)
			{
				const UTerCharacterMovementProfile* Data = GetLocomotionData();
				const float Progress = FMath::Clamp((Instance->GetPosition() - JumpAttackRiseStartTime) /
					(JumpAttackRiseEndTime - JumpAttackRiseStartTime), 0.0f, 1.0f);
				const float RiseAlpha = FMath::Clamp(Data->JumpAttackRiseCurve.GetRichCurveConst()->Eval(Progress), 0.0f, 1.0f);
				const FVector::FReal TargetZ = JumpAttackRiseStartZ + FMath::Max(0.0f, Data->JumpAttackRiseHeight) * RiseAlpha;
				FHitResult Hit;
				SafeMoveUpdatedComponent(FVector(0.0, 0.0, TargetZ - UpdatedComponent->GetComponentLocation().Z),
					UpdatedComponent->GetComponentQuat(), true, Hit);
			}
			return;
		}
		Velocity.X = 0.0;
		Velocity.Y = 0.0;
		const float RemainingDistance = FMath::Max(0.0f,
			JumpAttackTargetDistance - JumpAttackLandingSlideDistance - GetJumpAttackTravelledDistance());
		if (!bJumpAttackForwardBlocked && RemainingDistance > UE_KINDA_SMALL_NUMBER && JumpAttackForwardTimeRemaining > 0.0f)
		{
			const float MoveTime = FMath::Min(DeltaTime, JumpAttackForwardTimeRemaining);
			const float MoveDistance = FMath::Min(RemainingDistance, JumpAttackForwardSpeed * MoveTime);
			FHitResult Hit;
			SafeMoveUpdatedComponent(JumpAttackForwardDirection * MoveDistance, UpdatedComponent->GetComponentQuat(), true, Hit);
			JumpAttackForwardTimeRemaining = FMath::Max(0.0f, JumpAttackForwardTimeRemaining - MoveTime);
			bJumpAttackForwardBlocked = Hit.IsValidBlockingHit();
		}
	}
	Super::PhysFalling(DeltaTime, Iterations);
}

FVector UTerCharacterMovementComponent::CalcAnimRootMotionVelocity(const FVector& RootMotionDeltaMove, float DeltaSeconds,
	const FVector& CurrentVelocity) const
{
	FVector Result = Super::CalcAnimRootMotionVelocity(RootMotionDeltaMove, DeltaSeconds, CurrentVelocity);
	const FVector Step = FVector(Result.X, Result.Y, 0.0) * DeltaSeconds;
	if (!(IsFlying() || IsFalling()) || DeltaSeconds <= 0.0f || !CharacterOwner || Step.IsNearlyZero())
	{
		return Result;
	}
	// Airborne attack root motion rode over enemy capsules (their rounded tops) and landed late on their heads.
	// Treat each enemy as a vertical cylinder: stop the horizontal advance at its side and keep the animated descent,
	// so the descent never touches the capsule top.
	// Vertical reach of the cylinder test; covers the jump height above an enemy's head.
	constexpr double AirborneEnemyStopHalfHeight = 500.0;
	const FVector Origin = UpdatedComponent->GetComponentLocation();
	const float OwnRadius = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const double Reach = OwnRadius + Step.Size();
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, FCollisionObjectQueryParams(TerObjectType::Enemy),
		FCollisionShape::MakeBox(FVector(Reach, Reach, AirborneEnemyStopHalfHeight)),
		FCollisionQueryParams(SCENE_QUERY_STAT(TerAirborneRootMotionEnemyStop), false, CharacterOwner));
	TArray<const APawn*, TInlineAllocator<4>> Visited;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const APawn* Enemy = Cast<APawn>(Overlap.GetActor());
		if (!Enemy || Visited.Contains(Enemy))
		{
			continue;
		}
		Visited.Add(Enemy);
		float Radius, HalfHeight;
		Enemy->GetSimpleCollisionCylinder(Radius, HalfHeight);
		const FVector ToEnemy = FVector(Enemy->GetActorLocation() - Origin) * FVector(1.0, 1.0, 0.0);
		const FVector Direction = ToEnemy.GetSafeNormal();
		const double Toward = FVector::DotProduct(Result, Direction);
		if (Direction.IsNearlyZero() || Toward <= 0.0)
		{
			continue;
		}
		const double Gap = ToEnemy.Size() - Radius - OwnRadius;
		const double AllowedToward = FMath::Max(0.0, Gap) / DeltaSeconds;
		if (Toward > AllowedToward)
		{
			Result -= Direction * (Toward - AllowedToward);
			CollisionDebug.StopPawn = Enemy;
			CollisionDebug.StopGap = Gap;
			CollisionDebug.StopRemovedSpeed = Toward - AllowedToward;
			CollisionDebug.StopTime = GetWorld()->GetTimeSeconds();
		}
	}
	return Result;
}

void UTerCharacterMovementComponent::HandleImpact(const FHitResult& Hit, float TimeSlice, const FVector& MoveDelta)
{
	CollisionDebug.ImpactActor = Hit.GetActor();
	CollisionDebug.ImpactNormal = Hit.ImpactNormal;
	CollisionDebug.ImpactTime = GetWorld()->GetTimeSeconds();
	if (bJumpAttackLandingSliding && Hit.IsValidBlockingHit() && !IsWalkable(Hit) &&
		FVector::DotProduct(Hit.Normal, JumpAttackLandingSlideDirection) < -UE_KINDA_SMALL_NUMBER)
	{
		bJumpAttackForwardBlocked = true;
		StopJumpAttackLandingSlide();
	}
	Super::HandleImpact(Hit, TimeSlice, MoveDelta);
}

void UTerCharacterMovementComponent::InitializeLocomotion(UEnhancedInputComponent* InputComponent,
	const UInputAction* MoveAction, const UInputAction* WorldSpaceMoveAction, const UInputAction* SprintAction)
{
	SetSprintStateActive(false);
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
	if (bInteractionApproach) return !InteractionApproachInput.IsNearlyZero();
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

namespace TerAttackAim
{
	/** Lock-on framing point, replaced by the target's attack aim point unless the player picked a named lock-on point.
	 *  bOutOverridden: the target supplied its own point, so reach is measured to that point instead of its capsule. */
	bool TryGetAttackAimPoint(const UTerLockOnComponent* LockOn, const AActor* Target, const AActor* Attacker, FVector& OutLocation,
		bool* bOutOverridden = nullptr)
	{
		if (bOutOverridden) { *bOutOverridden = false; }
		if (!LockOn || !Target || !LockOn->TryGetFramingTargetLocation(Target, OutLocation)) { return false; }
		if (Target == LockOn->GetLockOnTarget() && !LockOn->GetLockOnPointId().IsNone()) { return true; }
		FVector AimLocation;
		if (const ITerLockOnTarget* Aimable = Cast<ITerLockOnTarget>(Target);
			Aimable && Aimable->TryGetAttackAimLocation(Attacker, AimLocation))
		{
			OutLocation = AimLocation;
			if (bOutOverridden) { *bOutOverridden = true; }
		}
		return true;
	}
}

bool UTerCharacterMovementComponent::GetLockOnAttackFacingYaw(float& OutYaw) const
{
	const UTerLockOnComponent* LockOn = CharacterOwner->FindComponentByClass<UTerLockOnComponent>();
	FVector TargetLocation;
	if (LockOn && LockOn->GetLockOnTarget()
		&& TerAttackAim::TryGetAttackAimPoint(LockOn, LockOn->GetLockOnTarget(), CharacterOwner, TargetLocation))
	{
		const FVector TargetDirection = (TargetLocation - CharacterOwner->GetActorLocation()).GetSafeNormal2D();
		if (!TargetDirection.IsNearlyZero())
		{
			OutYaw = TargetDirection.Rotation().Yaw;
			return true;
		}
	}
	return GetLockOnFacingYaw(OutYaw);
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

void UTerCharacterMovementComponent::BeginAttackRotation(const float SearchDistanceOverride, const float SearchHalfAngleOverride)
{
	bAttackRotationAllowed = true;
	EndAttackAimAssist();
	EndAttackAimGuide();
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	const float SearchDistance = SearchDistanceOverride > 0.0f ? SearchDistanceOverride : Data->AttackAimAssistSearchDistance;
	const float SearchHalfAngle = SearchHalfAngleOverride > 0.0f ? SearchHalfAngleOverride : Data->AttackAimAssistSearchHalfAngle;
	FString* DebugResult = nullptr;
#if !UE_BUILD_SHIPPING
	FString SearchResult;
	UTerPlayerDebugComponent* Debug = CharacterOwner ? CharacterOwner->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr;
	if (Debug && Debug->DebugMode == ETerPlayerDebugMode::Targeting && CharacterOwner->IsLocallyControlled())
	{
		DebugResult = &SearchResult;
	}
#endif
	float LockOnYaw;
	if (HasValidData() && Data->bEnableAttackAimAssist && Data->AttackAimAssistDuration > 0.0f &&
		Data->AttackAimAssistRotationSpeed > 0.0f && !GetLockOnFacingYaw(LockOnYaw))
	{
		AttackAimAssistTarget = FindAttackAimAssistTarget(SearchDistance, SearchHalfAngle, AttackAimAssistYaw, DebugResult);
		if (AttackAimAssistTarget.IsValid())
		{
			AttackAimAssistTimeRemaining = Data->AttackAimAssistDuration;
			// Commit first, then capture the yaw from the committed aim point.
			if (ITerLockOnTarget* Aimable = Cast<ITerLockOnTarget>(AttackAimAssistTarget.Get()))
			{
				Aimable->CommitAttackAim(CharacterOwner);
				FVector AimLocation;
				const FVector AimDirection = TerAttackAim::TryGetAttackAimPoint(
					CharacterOwner->FindComponentByClass<UTerLockOnComponent>(), AttackAimAssistTarget.Get(), CharacterOwner, AimLocation)
					? (AimLocation - CharacterOwner->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
				if (!AimDirection.IsNearlyZero())
				{
					AttackAimAssistYaw = AimDirection.Rotation().Yaw;
				}
			}
		}
	}
	else if (const UTerLockOnComponent* LockOn = CharacterOwner ? CharacterOwner->FindComponentByClass<UTerLockOnComponent>() : nullptr)
	{
		if (ITerLockOnTarget* Locked = Cast<ITerLockOnTarget>(LockOn->GetLockOnTarget()))
		{
			Locked->CommitAttackAim(CharacterOwner);
		}
	}
	PreviousAttackAimAssistTarget = AttackAimAssistTarget;
	AttackAimGuideTarget = AttackAimAssistTarget;
#if !UE_BUILD_SHIPPING
	if (DebugResult)
	{
		if (SearchResult.IsEmpty())
		{
			SearchResult = FString::Printf(TEXT("Search SKIPPED: MovementValid=%s Enabled=%s Duration=%.3f Speed=%.1f LockOn=%s"),
				*LexToString(HasValidData()), *LexToString(Data->bEnableAttackAimAssist), Data->AttackAimAssistDuration,
				Data->AttackAimAssistRotationSpeed, *LexToString(HasValidData() && GetLockOnFacingYaw(LockOnYaw)));
		}
		Debug->RecordAttackAimAssistTarget(AttackAimAssistTarget.Get(), SearchResult);
	}
#endif
}

void UTerCharacterMovementComponent::EndAttackRotation()
{
	bAttackRotationAllowed = false;
	EndAttackAimAssist();
}

void UTerCharacterMovementComponent::EndAttackAimAssist()
{
	AttackAimAssistTarget.Reset();
	AttackAimAssistTimeRemaining = 0.0f;
}

void UTerCharacterMovementComponent::BeginAttackAimGuide(const float RotationSpeed, const float StopDistance, const float MaxAngle)
{
	if (!GetLocomotionData()->bEnableAttackAimAssist || !AttackAimGuideTarget.IsValid() || RotationSpeed <= 0.0f)
	{
		return;
	}
	bAttackAimGuideActive = true;
	AttackAimGuideRotationSpeed = RotationSpeed;
	AttackAimGuideStopDistance = StopDistance;
	AttackAimGuideMinDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(MaxAngle, 0.0f, 180.0f)));
}

bool UTerCharacterMovementComponent::GetAttackAimGuideYaw(float& OutYaw)
{
	const UTerLockOnComponent* LockOn = CharacterOwner->FindComponentByClass<UTerLockOnComponent>();
	AActor* Target = AttackAimGuideTarget.Get();
	FVector TargetLocation;
	bool bAimPointOverridden;
	if (TerAttackAim::TryGetAttackAimPoint(LockOn, Target, CharacterOwner, TargetLocation, &bAimPointOverridden))
	{
		const FVector Origin = CharacterOwner->GetActorLocation();
		const FVector TargetDirection = (TargetLocation - Origin).GetSafeNormal2D();
		float Radius, HalfHeight;
		Target->GetSimpleCollisionCylinder(Radius, HalfHeight);
		const double CapsuleGap = FVector::Dist2D(Origin, Target->GetActorLocation()) - Radius;
		const double Gap = (bAimPointOverridden ? FMath::Min(CapsuleGap, FVector::Dist2D(Origin, TargetLocation)) : CapsuleGap)
			- CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleRadius();
		const double Dot = FVector::DotProduct(CharacterOwner->GetActorForwardVector().GetSafeNormal2D(), TargetDirection);
		// Stop once close enough or once the target has slipped to the side/behind, so the dash never U-turns.
		if (!TargetDirection.IsNearlyZero() && Gap > AttackAimGuideStopDistance && Dot >= AttackAimGuideMinDot)
		{
			OutYaw = TargetDirection.Rotation().Yaw;
			return true;
		}
	}
	EndAttackAimGuide();
	return false;
}

AActor* UTerCharacterMovementComponent::FindAttackAimAssistTarget(const float SearchDistance, const float SearchHalfAngle,
	float& OutYaw, FString* OutDebugResult) const
{
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	const UTerLockOnComponent* LockOn = CharacterOwner->FindComponentByClass<UTerLockOnComponent>();
	if (!LockOn || SearchDistance <= 0.0f || SearchHalfAngle <= 0.0f)
	{
		if (OutDebugResult)
		{
			*OutDebugResult = TEXT("Search aborted: missing LockOn component or nonpositive distance/half-angle");
		}
		return nullptr;
	}
	const FVector Origin = CharacterOwner->GetActorLocation();
	const float OwnerRadius = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float OwnerBottom = Origin.Z - CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FVector Direction = GetWorldMovementInput().GetSafeNormal2D();
	if (Direction.IsNearlyZero())
	{
		Direction = CharacterOwner->GetActorForwardVector().GetSafeNormal2D();
	}
	const double MinDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(SearchHalfAngle, 0.0f, 90.0f)));
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerAttackAimAssist), false, CharacterOwner);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity,
		FCollisionObjectQueryParams(TerObjectType::Enemy),
		FCollisionShape::MakeSphere(SearchDistance + OwnerRadius), QueryParams);
	if (OutDebugResult)
	{
		*OutDebugResult = FString::Printf(TEXT("Search EXECUTED: overlaps=%d range=%.0f half-angle=%.0f\n"),
			Overlaps.Num(), SearchDistance, SearchHalfAngle);
	}
	FCollisionResponseParams ObstacleResponses(ECR_Ignore);
	ObstacleResponses.CollisionResponse.SetResponse(ECC_WorldStatic, ECR_Block);
	ObstacleResponses.CollisionResponse.SetResponse(ECC_WorldDynamic, ECR_Block);
	ObstacleResponses.CollisionResponse.SetResponse(TerObjectType::Obstacle, ECR_Block);
	TSet<AActor*> Visited;
	AActor* BestTarget = nullptr;
	double BestScore = TNumericLimits<double>::Max();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		APawn* Candidate = Cast<APawn>(Overlap.GetActor());
		if (!Candidate || Candidate == CharacterOwner || Visited.Contains(Candidate))
		{
			continue;
		}
		Visited.Add(Candidate);
		FVector TargetLocation;
		bool bAimPointOverridden;
		if (!TerAttackAim::TryGetAttackAimPoint(LockOn, Candidate, CharacterOwner, TargetLocation, &bAimPointOverridden))
		{
			if (OutDebugResult)
			{
				*OutDebugResult += Candidate->GetName() + TEXT(": rejected by target eligibility (dead/appearing/interface)\n");
			}
			continue;
		}
		float Radius, HalfHeight;
		Candidate->GetSimpleCollisionCylinder(Radius, HalfHeight);
		const FVector CandidateOrigin = Candidate->GetActorLocation();
		// A target-supplied aim point (e.g. a far-reaching leg) also counts as reachable, on top of the capsule.
		const double CapsuleGap = FVector::Dist2D(Origin, CandidateOrigin) - Radius;
		const double Distance = FMath::Max(0.0, (bAimPointOverridden
			? FMath::Min(CapsuleGap, FVector::Dist2D(Origin, TargetLocation)) : CapsuleGap) - OwnerRadius);
		const FVector TargetDirection = (TargetLocation - Origin).GetSafeNormal2D();
		const double Dot = FVector::DotProduct(Direction, TargetDirection);
		const double HeightDifference = FMath::Abs(CandidateOrigin.Z - HalfHeight - OwnerBottom);
		if (OutDebugResult)
		{
			*OutDebugResult += FString::Printf(TEXT("%s: gap=%.1f/%.1f angle=%.1f/%.1f height=%.1f/%.1f\n"),
				*Candidate->GetName(), Distance, SearchDistance,
				FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Dot, -1.0, 1.0))), SearchHalfAngle,
				HeightDifference, Data->AttackAimAssistMaxHeightDifference);
		}
		if (Distance > SearchDistance || TargetDirection.IsNearlyZero() || Dot < MinDot ||
			HeightDifference > Data->AttackAimAssistMaxHeightDifference)
		{
			if (OutDebugResult)
			{
				*OutDebugResult += FString::Printf(TEXT("  rejected: distance=%s angle=%s height=%s zero-direction=%s\n"),
					*LexToString(Distance > SearchDistance), *LexToString(Dot < MinDot),
					*LexToString(HeightDifference > Data->AttackAimAssistMaxHeightDifference), *LexToString(TargetDirection.IsNearlyZero()));
			}
			continue;
		}
		double Score = 0.7 * (1.0 - Dot) / FMath::Max(1.0 - MinDot, UE_DOUBLE_SMALL_NUMBER)
			+ 0.3 * Distance / SearchDistance;
		if (Candidate == PreviousAttackAimAssistTarget.Get())
		{
			Score -= FMath::Max(0.0f, Data->AttackAimAssistPreviousTargetBonus);
		}
		if (Score >= BestScore)
		{
			if (OutDebugResult)
			{
				*OutDebugResult += TEXT("  lower priority than current best\n");
			}
			continue;
		}
		FCollisionQueryParams VisibilityParams = QueryParams;
		VisibilityParams.AddIgnoredActor(Candidate);
		bool bBlocked;
		if (OutDebugResult)
		{
			FHitResult ObstacleHit;
			bBlocked = GetWorld()->LineTraceSingleByChannel(ObstacleHit, CharacterOwner->GetPawnViewLocation(),
				TargetLocation, ECC_Visibility, VisibilityParams, ObstacleResponses);
			if (bBlocked)
			{
				*OutDebugResult += FString::Printf(TEXT("  blocked by %s / %s\n"),
					*GetNameSafe(ObstacleHit.GetActor()), *GetNameSafe(ObstacleHit.GetComponent()));
			}
		}
		else
		{
			bBlocked = GetWorld()->LineTraceTestByChannel(CharacterOwner->GetPawnViewLocation(), TargetLocation,
				ECC_Visibility, VisibilityParams, ObstacleResponses);
		}
		if (bBlocked)
		{
			continue;
		}
		BestTarget = Candidate;
		BestScore = Score;
		OutYaw = TargetDirection.Rotation().Yaw;
		if (OutDebugResult)
		{
			*OutDebugResult += FString::Printf(TEXT("  best so far, cost=%.3f yaw=%.1f\n"), Score, OutYaw);
		}
	}
	return BestTarget;
}

float UTerCharacterMovementComponent::GetAttackRotationYaw(float DeltaTime, float& OutRotationDelta)
{
	// Lock-on takes priority over movement input; neutral unlocked attacks keep the current facing.
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	OutRotationDelta = Data->AttackRotationSpeed * DeltaTime;
	float LockOnYaw;
	if (GetLockOnAttackFacingYaw(LockOnYaw))
	{
		EndAttackAimAssist();
		return LockOnYaw;
	}
	if (bAttackAimGuideActive)
	{
		float GuideYaw;
		if (GetAttackAimGuideYaw(GuideYaw))
		{
			OutRotationDelta = AttackAimGuideRotationSpeed * DeltaTime;
			return GuideYaw;
		}
		if (!bAttackRotationAllowed && !bAttackRotationWindowActive)
		{
			// The guide was the only rotation source; do not hand the rest of the window to movement input.
			OutRotationDelta = 0.0f;
			return CharacterOwner->GetActorRotation().Yaw;
		}
	}
	if (Data->bEnableAttackAimAssist && AttackAimAssistTimeRemaining > 0.0f)
	{
		const UTerLockOnComponent* LockOn = CharacterOwner->FindComponentByClass<UTerLockOnComponent>();
		FVector TargetLocation;
		if (LockOn && LockOn->TryGetFramingTargetLocation(AttackAimAssistTarget.Get(), TargetLocation))
		{
			// Keep the direction captured at attack start; moving targets do not steer this attack.
			OutRotationDelta = FMath::Max(0.0f, Data->AttackAimAssistRotationSpeed)
				* FMath::Min(DeltaTime, AttackAimAssistTimeRemaining);
			return AttackAimAssistYaw;
		}
	}
	EndAttackAimAssist();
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

void UTerCharacterMovementComponent::ApplySpatialTransition(const FTransform& Transform)
{
	const float DeltaYaw = Transform.Rotator().Yaw;
	MovementReferenceYaw = FRotator::NormalizeAxis(MovementReferenceYaw + DeltaYaw);
	SmoothedMovementReferenceYaw = FRotator::NormalizeAxis(SmoothedMovementReferenceYaw + DeltaYaw);

	DashDirection = Transform.TransformVectorNoScale(DashDirection);
	InteractionApproachInput = Transform.TransformVectorNoScale(InteractionApproachInput);
	JumpAttackForwardDirection = Transform.TransformVectorNoScale(JumpAttackForwardDirection);
	JumpAttackLandingSlideDirection = Transform.TransformVectorNoScale(JumpAttackLandingSlideDirection);
	JumpAttackStartLocation = Transform.TransformPosition(JumpAttackStartLocation);
	// Spatial transitions contain only yaw and translation, so world height shifts by translation Z.
	JumpAttackRiseStartZ += Transform.GetTranslation().Z;
	Acceleration = Transform.TransformVectorNoScale(Acceleration);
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
	if (bInteractionApproach) return InteractionApproachInput;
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
	const float RechargeTime = GetDashRechargeTime();
	auto* Time = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>();
	if (RechargeTime > 0.0f && !Time) return false;
	StopJumpAttackLandingSlide();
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
	ConsumeDashAttack();
	bIsDashing = true;
	if (RechargeTime > 0.0f)
	{
		if (UsedDashCharges == 0)
		{
			DashRechargeTimeRemaining = RechargeTime;
			NextDashRechargeTime = Time->GetTimeSeconds(ETerTimeBasis::Player) + RechargeTime;
		}
		++UsedDashCharges;
		if (!DashRechargeTickerHandle.IsValid())
		{
			DashRechargeTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
				FTickerDelegate::CreateUObject(this, &ThisClass::UpdateDashCharges));
		}
	}
	SetSprintRequested(false);
	CharacterOwner->ConsumeMovementInputVector();
	FGameplayEventData Event;
	Event.Instigator = CharacterOwner;
	Event.EventMagnitude = GetDashCharges();
	UTerPlayerEventLibrary::SendPlayerGameplayEvent(CharacterOwner, TerPlayerEventTags::Dash_Started, Event);
	BroadcastDashCharges();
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
	const UWorld* World = GetWorld();
	DashAttackWindowEnd = bRequestSprint && World
		? World->GetAudioTimeSeconds() + FMath::Max(0.0f, GetLocomotionData()->DashAttackGraceTime) : 0.0;
	if (!bRequestSprint)
	{
		Velocity.X = 0.0;
		Velocity.Y = 0.0;
	}
	SetSprintRequested(bRequestSprint && IsSprintInputHeld());
}

bool UTerCharacterMovementComponent::CanDashAttack() const
{
	const UWorld* World = GetWorld();
	return !IsDashing() && IsMovingOnGround() && World && World->GetAudioTimeSeconds() < DashAttackWindowEnd;
}

int32 UTerCharacterMovementComponent::GetDashCharges() const
{
	return FMath::Max(0, GetMaxDashCharges()
		- (GetDashRechargeTime() > 0.0f ? UsedDashCharges : 0));
}

float UTerCharacterMovementComponent::GetDashRechargeTime() const
{
	const float BaseTime = GetLocomotionData()->DashRechargeTime;
	if (BaseTime <= 0.0f)
	{
		return BaseTime;
	}
	const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
	const float Reduction = AbilitySystem && AbilitySystem->HasAttributeSetForAttribute(
		UTerPlayerAttributeSet::GetDashRechargeTimeReductionAttribute())
		? AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetDashRechargeTimeReductionAttribute()) : 0.0f;
	static constexpr float MinRechargeTime = 0.25f;
	return FMath::Max(FMath::Min(BaseTime, MinRechargeTime), BaseTime - FMath::Max(0.0f, Reduction));
}

float UTerCharacterMovementComponent::GetEffectiveDashSpeed() const
{
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	if (!Data)
	{
		return 0.0f;
	}
	const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
	const float DistanceMultiplier = AbilitySystem && AbilitySystem->HasAttributeSetForAttribute(
		UTerPlayerAttributeSet::GetDashDistanceMultiplierAttribute())
		? AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetDashDistanceMultiplierAttribute()) : 1.0f;
	return Data->DashSpeed * DistanceMultiplier;
}

int32 UTerCharacterMovementComponent::GetMaxDashCharges() const
{
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
	const float Bonus = AbilitySystem && AbilitySystem->HasAttributeSetForAttribute(
		UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute())
		? AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute()) : 0.0f;
	// Keep spent charges and the running recharge timer, including when the new maximum is below spent charges.
	const int64 Maximum = FMath::Clamp<int64>(static_cast<int64>(Data->DashMaxCharges) + FMath::FloorToInt(Bonus), 0, MAX_int32);
	return static_cast<int32>(Maximum);
}

void UTerCharacterMovementComponent::BroadcastDashCharges(bool bForce) const
{
	if (!CharacterOwner || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}
	FTerPlayerUIDashMessage Message;
	Message.Pawn = CharacterOwner;
	Message.MaxCharges = GetMaxDashCharges();
	Message.Charges = FMath::Max(0, Message.MaxCharges
		- (GetDashRechargeTime() > 0.0f ? UsedDashCharges : 0));
	if (UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
		AbilitySystem && AbilitySystem->AbilityActorInfo.IsValid())
	{
		for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
		{
			if (Spec.Ability && Spec.Ability->IsA<UTerGameplayAbility_Dash>())
			{
				Message.bCanDash = Spec.Ability->CanActivateAbility(Spec.Handle, AbilitySystem->AbilityActorInfo.Get());
				break;
			}
		}
	}
	if (!bForce && LastDashCharges == Message.Charges && LastMaxDashCharges == Message.MaxCharges
		&& bLastCanDash == Message.bCanDash)
	{
		return;
	}
	LastDashCharges = Message.Charges;
	LastMaxDashCharges = Message.MaxCharges;
	bLastCanDash = Message.bCanDash;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_Dash_Changed, Message);
}

bool UTerCharacterMovementComponent::UpdateDashCharges(float)
{
	const float RechargeTime = GetDashRechargeTime();
	const int32 PreviousUsedCharges = UsedDashCharges;
	if (RechargeTime <= 0.0f)
	{
		UsedDashCharges = 0;
	}
	else if (UsedDashCharges > 0)
	{
		auto* Time = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>();
		if (!Time) return true;
		const double Now = Time->GetTimeSeconds(ETerTimeBasis::Player);
		while (UsedDashCharges > 0 && Now >= NextDashRechargeTime)
		{
			--UsedDashCharges;
			NextDashRechargeTime += RechargeTime;
		}
		DashRechargeTimeRemaining = static_cast<float>(FMath::Max(0.0, NextDashRechargeTime - Now));
	}
	const bool bKeepTicking = UsedDashCharges > 0;
	if (!bKeepTicking)
	{
		DashRechargeTimeRemaining = 0.0f;
		NextDashRechargeTime = -1.0;
		DashRechargeTickerHandle.Reset();
	}
	if (PreviousUsedCharges != UsedDashCharges)
	{
		BroadcastDashCharges();
	}
	return bKeepTicking;
}

float UTerCharacterMovementComponent::GetDashProgress() const
{
	return DashDuration > 0.0f ? FMath::Clamp(DashElapsedTime / DashDuration, 0.0f, 1.0f) : 0.0f;
}

void UTerCharacterMovementComponent::SetGASPCharacterTurnInPlace(float CurrentYaw, float TargetYaw, float TurnSpeed)
{
	const USkeletalMeshComponent* Mesh = CharacterOwner ? CharacterOwner->GetMesh() : nullptr;
	if (!Mesh)
	{
		ClearGASPCharacterTurnInPlace();
		return;
	}

	// Match FixedTurn's direction choice when the headings are exactly opposite.
	const float FirstStepYaw = FMath::FixedTurn(CurrentYaw, TargetYaw, 1.0f);
	const float TurnDirection = FMath::Sign(FMath::FindDeltaAngleDegrees(CurrentYaw, FirstStepYaw));
	const float RemainingYaw = FMath::Abs(FMath::FindDeltaAngleDegrees(CurrentYaw, TargetYaw));
	GASPCharacterTurnMeshFacing = Mesh->GetComponentQuat();
	GASPCharacterTurnRemainingYaw = TurnDirection * RemainingYaw;
	GASPCharacterTurnSpeed = TurnSpeed;
}

void UTerCharacterMovementComponent::ClearGASPCharacterTurnInPlace()
{
	GASPCharacterTurnSpeed = 0.0f;
}

bool UTerCharacterMovementComponent::ApplyGASPCharacterTurnTrajectory(FTransformTrajectory& Trajectory) const
{
	if (GASPCharacterTurnSpeed <= 0.0f)
	{
		return false;
	}

	const float YawMagnitude = FMath::Abs(GASPCharacterTurnRemainingYaw);
	const float YawSign = FMath::Sign(GASPCharacterTurnRemainingYaw);
	for (FTransformTrajectorySample& Sample : Trajectory.Samples)
	{
		if (Sample.TimeInSeconds >= 0.0f)
		{
			const float TurnAngle = YawSign * FMath::Min(YawMagnitude, GASPCharacterTurnSpeed * Sample.TimeInSeconds);
			const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(TurnAngle));
			Sample.Facing = Turn * GASPCharacterTurnMeshFacing;
		}
	}

	return true;
}

float UTerCharacterMovementComponent::GetMaxSpeed() const
{
	if (bInteractionApproach) return InteractionApproachSpeed;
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
	if (bInteractionApproach) return true;
	const UTerPlayerCombatComponent* Combat = CharacterOwner ? CharacterOwner->FindComponentByClass<UTerPlayerCombatComponent>() : nullptr;
	if (Combat && Combat->DoesReactionBlockMovement()) return true;
	if (!MovementModifierSet)
	{
		return false;
	}
	const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
	return MovementModifierSet->ShouldBlockMovementInput(AbilitySystem);
}

void UTerCharacterMovementComponent::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	if (bJumpAttackLandingSliding && IsMovingOnGround() && DeltaTime >= MIN_TICK_TIME)
	{
		const float StartAlpha = FMath::Clamp(JumpAttackLandingSlideElapsed / JumpAttackLandingSlideDuration, 0.0f, 1.0f);
		JumpAttackLandingSlideElapsed = FMath::Min(JumpAttackLandingSlideElapsed + DeltaTime, JumpAttackLandingSlideDuration);
		const float EndAlpha = JumpAttackLandingSlideElapsed / JumpAttackLandingSlideDuration;
		const float MoveDistance = JumpAttackLandingSlideDistance * (FMath::Square(1.0f - StartAlpha) - FMath::Square(1.0f - EndAlpha));
		const float RemainingDistance = FMath::Max(0.0f, JumpAttackTargetDistance - GetJumpAttackTravelledDistance());
		Velocity = JumpAttackLandingSlideDirection * (FMath::Min(MoveDistance, RemainingDistance) / DeltaTime);
		Acceleration = FVector::ZeroVector;
		return;
	}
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
	if (bJumpAttackLandingSliding)
	{
		const float SlideTime = FMath::Min(DeltaTime, JumpAttackLandingSlideDuration - JumpAttackLandingSlideElapsed);
		if (SlideTime >= MIN_TICK_TIME)
		{
			Super::PhysWalking(SlideTime, Iterations);
		}
		if (SlideTime < MIN_TICK_TIME || !IsMovingOnGround() ||
			JumpAttackLandingSlideElapsed >= JumpAttackLandingSlideDuration - UE_KINDA_SMALL_NUMBER ||
			GetJumpAttackTravelledDistance() >= JumpAttackTargetDistance - UE_KINDA_SMALL_NUMBER)
		{
			StopJumpAttackLandingSlide();
		}
		if (DeltaTime - SlideTime >= MIN_TICK_TIME)
		{
			StartNewPhysics(DeltaTime - SlideTime, Iterations);
		}
		return;
	}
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
	GuardTurnDirection = 0.0f;
	GuardTurnPlayRate = 1.0f;
	if (bDroneKickRecoveryActive)
	{
		bGuardTurning = false;
		return;
	}
	const ATerCharacter* Character = Cast<ATerCharacter>(CharacterOwner);
	const UTerPlayerCombatComponent* Combat = Character ? Character->GetPlayerCombatComponent() : nullptr;
	if (Combat && Combat->IsHeavyReacting())
	{
		bGuardTurning = false;
		return;
	}
	if (!bIsDashing)
	{
		float LockOnYaw;
		if (HasValidData() && (CharacterOwner->GetController() || bRunPhysicsWithNoController) &&
			bUseControllerDesiredRotation && !bOrientRotationToMovement && GetLockOnFacingYaw(LockOnYaw))
		{
			bGuardTurning = false;
			FRotator Rotation = UpdatedComponent->GetComponentRotation();
			Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, LockOnYaw, GetDeltaRotation(DeltaTime).Yaw);
			MoveUpdatedComponent(FVector::ZeroVector, Rotation, false);
			return;
		}
		if (HasValidData() && CharacterOwner->GetController() && bGuardMovement && IsMovingOnGround() &&
			!HasMovementInput() && Velocity.SizeSquared2D() <= 25.0f && !bFixedCameraMovementFacing &&
			bUseControllerDesiredRotation && !bOrientRotationToMovement)
		{
			const UTerLockOnComponent* LockOn = CharacterOwner->FindComponentByClass<UTerLockOnComponent>();
			if (LockOn && LockOn->IsLockedOn())
			{
				bGuardTurning = false;
				Super::PhysicsRotation(DeltaTime);
				return;
			}
			const UTerCharacterMovementProfile* Data = GetLocomotionData();
			FRotator Rotation = UpdatedComponent->GetComponentRotation();
			const float TargetYaw = CharacterOwner->GetController()->GetDesiredRotation().Yaw;
			const float YawDelta = FMath::FindDeltaAngleDegrees(Rotation.Yaw, TargetYaw);
			const float StartAngle = FMath::Clamp(Data->GuardTurnStartAngle, 0.1f, 180.0f);
			const float StopAngle = FMath::Clamp(Data->GuardTurnStopAngle, 0.0f, StartAngle - 0.1f);
			if (FMath::Abs(YawDelta) <= StopAngle)
			{
				bGuardTurning = false;
			}
			else if (FMath::Abs(YawDelta) >= StartAngle)
			{
				bGuardTurning = true;
			}
			const float TurnSpeed = FMath::Max(0.0f, Data->GuardTurnRotationSpeedCurve ?
				Data->GuardTurnRotationSpeedCurve->GetFloatValue(FMath::Abs(YawDelta)) : Data->GuardTurnRotationSpeed);
			if (bGuardTurning && TurnSpeed > 0.0f && DeltaTime > 0.0f)
			{
				Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, TargetYaw, TurnSpeed * DeltaTime);
				MoveUpdatedComponent(FVector::ZeroVector, Rotation, false);
				GuardTurnDirection = FMath::Sign(YawDelta);
				GuardTurnPlayRate = TurnSpeed / FMath::Max(Data->GuardTurnRotationSpeed, 1.0f);
			}
			return;
		}
		bGuardTurning = false;
		Super::PhysicsRotation(DeltaTime);
	}
	else
	{
		bGuardTurning = false;
	}
}

void UTerCharacterMovementComponent::OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation,
	const FVector& OldVelocity)
{
	Super::OnMovementUpdated(DeltaSeconds, OldLocation, OldVelocity);
	CorrectAttackWallPenetration(DeltaSeconds, OldLocation);
	BroadcastHUDMotion();
}

void UTerCharacterMovementComponent::DeferActorCollisionRestore(const TArray<TWeakObjectPtr<AActor>>& Actors)
{
	const UCapsuleComponent* Capsule = CharacterOwner ? CharacterOwner->GetCapsuleComponent() : nullptr;
	if (!Capsule)
	{
		return;
	}
	for (const TWeakObjectPtr<AActor>& Actor : Actors)
	{
		if (Actor.IsValid() && Capsule->GetMoveIgnoreActors().Contains(Actor.Get()))
		{
			PendingActorCollisionRestores.AddUnique(Actor);
		}
	}
}

bool UTerCharacterMovementComponent::ClaimDeferredActorCollisionRestore(AActor* Actor)
{
	return PendingActorCollisionRestores.Remove(TWeakObjectPtr<AActor>(Actor)) > 0;
}

void UTerCharacterMovementComponent::UpdateDeferredActorCollisionRestores()
{
	if (PendingActorCollisionRestores.IsEmpty() || !CharacterOwner || !GetWorld() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
	// Deliberately do not copy MoveIgnoreActors: this query must still see the ignored furniture.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerDeferredCollisionRestore), false, CharacterOwner);
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		Capsule->GetScaledCapsuleRadius() + 1.0f, Capsule->GetScaledCapsuleHalfHeight() + 1.0f);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByChannel(Overlaps, Capsule->GetComponentLocation(), Capsule->GetComponentQuat(),
		Capsule->GetCollisionObjectType(), Shape, Params, Responses);
	for (int32 Index = PendingActorCollisionRestores.Num() - 1; Index >= 0; --Index)
	{
		AActor* Actor = PendingActorCollisionRestores[Index].Get();
		if (!Actor)
		{
			PendingActorCollisionRestores.RemoveAtSwap(Index);
			continue;
		}
		const bool bStillOverlapping = Overlaps.ContainsByPredicate([Actor](const FOverlapResult& Overlap)
		{
			return Overlap.bBlockingHit && Overlap.GetActor() == Actor;
		});
		if (!bStillOverlapping)
		{
			Capsule->IgnoreActorWhenMoving(Actor, false);
			PendingActorCollisionRestores.RemoveAtSwap(Index);
		}
	}
}

void UTerCharacterMovementComponent::ClearDeferredActorCollisionRestores()
{
	if (UCapsuleComponent* Capsule = CharacterOwner ? CharacterOwner->GetCapsuleComponent() : nullptr)
	{
		for (const TWeakObjectPtr<AActor>& Actor : PendingActorCollisionRestores)
		{
			if (Actor.IsValid())
			{
				Capsule->IgnoreActorWhenMoving(Actor.Get(), false);
			}
		}
	}
	PendingActorCollisionRestores.Reset();
}

void UTerCharacterMovementComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FTSTicker::GetCoreTicker().RemoveTicker(DashRechargeTickerHandle);
	DashRechargeTickerHandle.Reset();
	ClearDeferredActorCollisionRestores();
	SetSprintStateActive(false);
	HUDMotionRequest.Unregister();
	Super::EndPlay(EndPlayReason);
}

void UTerCharacterMovementComponent::HandleHUDMotionRequest(
	FGameplayTag, const FTerPlayerUIDashRequest& Message)
{
	if (Message.PlayerController && Message.PlayerController->GetPawn() == CharacterOwner)
	{
		BroadcastHUDMotion(true);
	}
}

void UTerCharacterMovementComponent::BroadcastHUDMotion(bool bForce)
{
	if (!CharacterOwner || !CharacterOwner->IsLocallyControlled()
		|| !UGameplayMessageSubsystem::HasInstance(this)) return;
	if (!bForce && LastHUDMovement.IsZero() && (bIsDashing || Velocity.SizeSquared2D() < 1.0)) return;
	const AController* Controller = CharacterOwner->GetController();
	if (!Controller) return;
	const FRotator CameraYaw(0.0, Controller->GetControlRotation().Yaw, 0.0);
	const FVector Relative = CameraYaw.UnrotateVector(bIsDashing ? FVector::ZeroVector : Velocity);
	FVector2D Direction = (FVector2D(Relative.Y, Relative.X)
		/ FMath::Max(1.0f, MaxWalkSpeed)).GetClampedToMaxSize(1.0);
	if (Relative.SizeSquared2D() < 1.0) Direction = FVector2D::ZeroVector;
	// 작은 속도 변화는 생략하되 정지 전환은 반드시 보내 미세한 UI 오프셋이 남지 않게 한다.
	const bool bStopped = Direction.IsZero() && !LastHUDMovement.IsZero();
	if (!bForce && !bStopped && Direction.Equals(LastHUDMovement, 0.01)) return;
	LastHUDMovement = Direction;
	FTerHUDMotionMessage Message;
	Message.Pawn = CharacterOwner;
	Message.Direction = Direction;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_HUD_Motion, Message);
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
	if (bJumpAttackLandingSliding && !IsMovingOnGround())
	{
		StopJumpAttackLandingSlide();
	}
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	JumpZVelocity = Data->JumpZVelocity;
	GravityScale = Data->GravityScale;
	if (bIsDashing)
	{
		DashElapsedTime += DeltaTime;
	}
	UpdateSmoothedMovementReferenceYaw(DeltaTime);
	// Keep input-dependent policy updates before Super consumes the pending input vector.
	if (LocomotionInputComponent.IsValid() && HasValidData() && !ShouldSkipUpdate(DeltaTime))
	{
		UpdateLocomotion(CharacterOwner->GetPendingMovementInputVector());
		const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CharacterOwner);
		const bool bIsCharging = AbilitySystem &&
			(AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_ChargeInput) ||
			 AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_Charge));
		if ((bAttackRotationAllowed || bAttackRotationWindowActive || bAttackAimGuideActive) && !bIsCharging && !bIsDashing && !bJumpAttacking && !bJumpAttackLandingSliding)
		{
			float RotationDelta;
			const float TargetYaw = GetAttackRotationYaw(DeltaTime, RotationDelta);
			FRotator Rotation = UpdatedComponent->GetComponentRotation();
			Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, TargetYaw, RotationDelta);
			MoveUpdatedComponent(FVector::ZeroVector, Rotation, false);
		}
	}
	else
	{
		SetSprintStateActive(false);
	}

	if (AttackAimAssistTimeRemaining > 0.0f)
	{
		AttackAimAssistTimeRemaining = FMath::Max(0.0f, AttackAimAssistTimeRemaining - DeltaTime);
		if (AttackAimAssistTimeRemaining <= 0.0f)
		{
			EndAttackAimAssist();
		}
	}
	UpdateAnimSpeedMatch(DeltaTime);

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateDeferredActorCollisionRestores();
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
	if (bInteractionApproach || bIsDashing || bDroneKickRecoveryActive || (AbilitySystem &&
		(AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_Attack) ||
		 AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_ChargeInput) ||
		 AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_Charge) ||
		 AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_HeavyGuard))))
	{
		bUseControllerDesiredRotation = false;
		bOrientRotationToMovement = false;
	}
	const UTerCharacterMovementProfile* Data = GetLocomotionData();
	RotationRate = FRotator(0.0, IsFalling() ? 200.0 : Data->NormalRotationSpeed, 0.0);

	Gait = CalculateDesiredGait(PendingInput);
	SetSprintStateActive(Gait == ETerLocomotionGait::Sprint || (IsDashing() && IsSprintInputHeld()));
	const FTerDirectionalSpeeds& Speeds = Gait == ETerLocomotionGait::Walk ? Data->WalkSpeeds :
		Gait == ETerLocomotionGait::Sprint ? Data->SprintSpeeds : Data->RunSpeeds;

	MaxWalkSpeed = CalculateDirectionalSpeed(Speeds, bUseControllerDesiredRotation);
	if (Gait != ETerLocomotionGait::Walk && AbilitySystem &&
		!AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_InCombat))
	{
		MaxWalkSpeed *= Gait == ETerLocomotionGait::Sprint ?
			Data->OutOfCombatSprintSpeedMultiplier : Data->OutOfCombatRunSpeedMultiplier;
	}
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
	if (bInteractionApproach || bGuardMovement)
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

bool UTerCharacterMovementComponent::IsSprintStateActive() const
{
	return bSprintStateActive;
}

void UTerCharacterMovementComponent::SetSprintStateActive(bool bActive)
{
	if (bSprintStateActive == bActive)
	{
		return;
	}

	bSprintStateActive = bActive;
	OnSprintStateChanged.Broadcast(bActive);
}

void UTerCharacterMovementComponent::SetComponentTickEnabled(bool bEnabled)
{
	Super::SetComponentTickEnabled(bEnabled);
	if (!bEnabled)
	{
		SetSprintStateActive(false);
	}
}
