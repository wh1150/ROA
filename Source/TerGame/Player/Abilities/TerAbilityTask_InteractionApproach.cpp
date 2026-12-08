#include "Player/Abilities/TerAbilityTask_InteractionApproach.h"

#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Interaction/TerInteractable.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Player/TerPlayerTags.h"

#if !UE_BUILD_SHIPPING
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"
#endif

namespace TerAbilityTask_InteractionApproachPrivate
{
	constexpr float MinTurnInPlaceYawDegrees = 50.0f;

#if !UE_BUILD_SHIPPING
	void DrawApproachPlan(const ATerCharacter* Player, const AActor* Target,
		const FTerInteractionApproachPlan& Plan, const FTransform& Goal, bool bFacingOnly, float Duration)
	{
		static const IConsoleVariable* DebugDraw = IConsoleManager::Get().FindConsoleVariable(TEXT("ter.Interaction.DebugDraw"));
		if (!DebugDraw || DebugDraw->GetInt() == 0 || !Player->IsPlayerControlled() || !Player->IsLocallyControlled())
		{
			return;
		}

		const UWorld* World = Player->GetWorld();
		const FVector Location = Player->GetActorLocation();
		const TCHAR* Mode = TEXT("Instant");
		if (Plan.Mode == ETerInteractionApproachMode::Points)
		{
			Mode = TEXT("Points");
		}
		else if (Plan.Mode == ETerInteractionApproachMode::Radius)
		{
			Mode = TEXT("Radius");
		}

		if (bFacingOnly)
		{
			const FVector Facing = Target->GetActorLocation() - Location;
			const float DesiredYaw = Facing.IsNearlyZero(0.01f) ? Player->GetActorRotation().Yaw : Facing.Rotation().Yaw;
			DrawDebugDirectionalArrow(World, Location, Location + FRotator(0.0f, DesiredYaw, 0.0f).Vector() * 100.0f,
				15.0f, FColor::Blue, false, Duration, 0, 2.0f);
			DrawDebugString(World, Location + FVector(0.0f, 0.0f, 60.0f),
				FString::Printf(TEXT("%s: no walking, target facing only"), Mode), nullptr, FColor::Blue, Duration);
			return;
		}

		const float Radius = Plan.Mode == ETerInteractionApproachMode::Radius ? Plan.Radius : Plan.AcceptanceRadius;
		DrawDebugString(World, Location + FVector(0.0f, 0.0f, 60.0f),
			FString::Printf(TEXT("%s: radius %.1fcm, yaw tolerance %.1fdeg"), Mode, Radius, Plan.YawAcceptanceDegrees),
			nullptr, FColor::Blue, Duration);
		DrawDebugLine(World, Location, Goal.GetLocation(), FColor::Yellow, false, Duration);
		DrawDebugSphere(World, Goal.GetLocation(), 5.0f, 8, FColor::Yellow, false, Duration);

		if (Plan.Mode == ETerInteractionApproachMode::Points)
		{
			const FVector Floor = Plan.ApproachFloor.GetLocation();
			DrawDebugDirectionalArrow(World, Floor, Floor + Plan.ApproachFloor.GetRotation().GetForwardVector() * 80.0f,
				15.0f, FColor::Blue, false, Duration, 0, 2.0f);
			DrawDebugSphere(World, Floor, 8.0f, 8, FColor::Blue, false, Duration);
			DrawDebugCircle(World, Floor, Radius, 32, FColor::Blue, false, Duration, 0, 1.0f,
				FVector::ForwardVector, FVector::RightVector, false);
		}
		else
		{
			DrawDebugCircle(World, Target->GetActorLocation(), Radius, 48, FColor::Blue, false, Duration, 0, 1.0f,
				FVector::ForwardVector, FVector::RightVector, false);
			const FVector Facing = Target->GetActorLocation() - Location;
			const float DesiredYaw = Facing.IsNearlyZero(0.01f) ? Player->GetActorRotation().Yaw : Facing.Rotation().Yaw;
			DrawDebugDirectionalArrow(World, Location, Location + FRotator(0.0f, DesiredYaw, 0.0f).Vector() * 80.0f,
				15.0f, FColor::Blue, false, Duration);
		}

		if (Plan.bHasArrival)
		{
			const FVector Arrival = Plan.ArrivalFloor.GetLocation();
			DrawDebugSphere(World, Arrival, 8.0f, 8, FColor::Orange, false, Duration);
			DrawDebugDirectionalArrow(World, Arrival, Arrival + Plan.ArrivalFloor.GetRotation().GetForwardVector() * 80.0f,
				15.0f, FColor::Orange, false, Duration, 0, 2.0f);
		}
	}
#endif
}

UTerAbilityTask_InteractionApproach::UTerAbilityTask_InteractionApproach()
{
	bTickingTask = true;
}

UTerAbilityTask_InteractionApproach* UTerAbilityTask_InteractionApproach::Create(UGameplayAbility* Owner,
	const FTerInteractionOption& Option)
{
	UTerAbilityTask_InteractionApproach* Task = NewAbilityTask<UTerAbilityTask_InteractionApproach>(Owner);
	Task->ActiveOption = Option;
	return Task;
}

UTerAbilityTask_InteractionApproach* UTerAbilityTask_InteractionApproach::CreateWithPlan(UGameplayAbility* Owner,
	const FTerInteractionOption& Option, const FTerInteractionApproachPlan& Plan)
{
	UTerAbilityTask_InteractionApproach* Task = Create(Owner, Option);
	Task->ApproachPlan = Plan;
	Task->bHasPlanOverride = true;
	return Task;
}

void UTerAbilityTask_InteractionApproach::Activate()
{
	Character = Cast<ATerCharacter>(GetAvatarActor());
	ATerCharacter* Player = Character.Get();
	AActor* Target = ActiveOption.Target.Get();
	const UAbilitySystemComponent* ASC = AbilitySystemComponent.Get();
	if (!ASC || ASC->HasMatchingGameplayTag(TerPlayerTags::State_InCombat)
		|| !IsValid(Player) || !IsValid(Target) || !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass()))
	{
		Complete(false);
		return;
	}
	UTerCharacterMovementComponent* Movement = Player->GetTerCharacterMovement();
	if (!Movement || Movement->IsInteractionApproaching()
		|| (!bHasPlanOverride && !ITerInteractable::Execute_TryGetInteractionApproachPlan(Target, Player, ActiveOption, ApproachPlan)))
	{
		Complete(false);
		return;
	}

	if (ApproachPlan.Mode != ETerInteractionApproachMode::Radius && ApproachPlan.Mode != ETerInteractionApproachMode::Points)
	{
		ApproachPlan.Mode = ETerInteractionApproachMode::Instant;
	}
	if (ApproachPlan.Mode == ETerInteractionApproachMode::Points)
	{
		Goal = ApproachPlan.ApproachFloor;
		Goal.AddToTranslation(FVector(0.0f, 0.0f, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
		if (Goal.ContainsNaN() || !FMath::IsFinite(ApproachPlan.AcceptanceRadius)
			|| FVector::DistSquared(Player->GetActorLocation(), Goal.GetLocation()) > FMath::Square(500.0f))
		{
			Complete(false);
			return;
		}
		ApproachPlan.AcceptanceRadius = FMath::Max(1.0f, ApproachPlan.AcceptanceRadius);
	}
	else
	{
		// Radius is horizontal and refers to the target's origin, regardless of origin height.
		Goal = Target->GetActorTransform();
		Goal.SetLocation(FVector(Goal.GetLocation().X, Goal.GetLocation().Y, Player->GetActorLocation().Z));
		const float Distance = FVector::Dist2D(Player->GetActorLocation(), Goal.GetLocation());
		if (ApproachPlan.Mode == ETerInteractionApproachMode::Radius
			&& (!FMath::IsFinite(ApproachPlan.Radius)
				|| (Distance > FMath::Max(1.0f, ApproachPlan.Radius) && Distance > 500.0f)))
		{
			Complete(false);
			return;
		}
		ApproachPlan.Radius = FMath::Max(1.0f, ApproachPlan.Radius);
	}

	if (!FMath::IsFinite(ApproachPlan.YawAcceptanceDegrees) || ApproachPlan.YawAcceptanceDegrees <= 0.0f)
	{
		Complete(false);
		return;
	}

	bFacingOnly = ApproachPlan.Mode == ETerInteractionApproachMode::Instant
		|| (ApproachPlan.Mode == ETerInteractionApproachMode::Radius
			&& FVector::Dist2D(Player->GetActorLocation(), Goal.GetLocation()) <= ApproachPlan.Radius);
#if !UE_BUILD_SHIPPING
	TerAbilityTask_InteractionApproachPrivate::DrawApproachPlan(Player, Target, ApproachPlan, Goal, bFacingOnly, 0.12f);
#endif
	if (bFacingOnly)
	{
		const UTerLockOnComponent* LockOn = Player->FindComponentByClass<UTerLockOnComponent>();
		if (!Movement->IsMovingOnGround() || Player->bUseControllerRotationYaw || (LockOn && LockOn->IsLockedOn()))
		{
			Complete(true);
			return;
		}
		FacingYaw = Player->GetActorRotation().Yaw;
		Player->OnCharacterMovementUpdated.AddDynamic(this, &ThisClass::HandleMovementUpdated);
		return;
	}
	if (!Movement->IsMovingOnGround())
	{
		Complete(false);
		return;
	}

	const FTerInteractionApproachSpeeds& Speeds = ApproachPlan.Speeds;
	if (!FMath::IsFinite(Speeds.MoveSpeed) || Speeds.MoveSpeed <= 0.0f
		|| !FMath::IsFinite(Speeds.CorrectionSpeed) || Speeds.CorrectionSpeed <= 0.0f
		|| !FMath::IsFinite(Speeds.FinalTurnSpeed) || Speeds.FinalTurnSpeed <= 0.0f)
	{
		Complete(false);
		return;
	}

	if (UTerLockOnComponent* LockOn = Player->FindComponentByClass<UTerLockOnComponent>())
	{
		LockOn->EndLockOn();
	}
	bPreviousControllerYaw = Player->bUseControllerRotationYaw;
	Player->bUseControllerRotationYaw = false;
	Player->ConsumeMovementInputVector();
	Movement->SetInteractionApproach(true);
	Movement->SetInteractionApproachSpeed(Speeds.MoveSpeed);
	bOwnsMovement = true;
	LastLocation = Player->GetActorLocation();

	if (ApproachPlan.Mode == ETerInteractionApproachMode::Points
		&& FVector::Dist2D(LastLocation, Goal.GetLocation()) <= ApproachPlan.AcceptanceRadius
		&& FMath::Abs(LastLocation.Z - Goal.GetLocation().Z) <= 30.0f
		&& Movement->Velocity.SizeSquared() <= FMath::Square(1.0f))
	{
		const float CurrentYaw = Player->GetActorRotation().Yaw;
		const float TargetYaw = Goal.Rotator().Yaw;
		const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(CurrentYaw, TargetYaw));
		// Match the GASP standing turn threshold while preserving each plan's acceptance.
		bTurningInPlace = YawError >= TerAbilityTask_InteractionApproachPrivate::MinTurnInPlaceYawDegrees
			&& YawError > ApproachPlan.YawAcceptanceDegrees;
		if (bTurningInPlace)
		{
			Movement->SetGASPCharacterTurnInPlace(CurrentYaw, TargetYaw, Speeds.FinalTurnSpeed);
		}
	}
}

void UTerAbilityTask_InteractionApproach::TickTask(float DeltaTime)
{
	Super::TickTask(DeltaTime);
	if (bFinishing)
	{
		return;
	}
	ATerCharacter* Player = Character.Get();
	AActor* Target = ActiveOption.Target.Get();
	UTerCharacterMovementComponent* Movement = IsValid(Player) ? Player->GetTerCharacterMovement() : nullptr;
	UAbilitySystemComponent* ASC = AbilitySystemComponent.Get();
	Elapsed += DeltaTime;
	if (!Movement || !IsValid(Target) || Target->IsActorBeingDestroyed() || !Player->GetController()
		|| (!bFacingOnly && !Movement->IsMovingOnGround()) || Elapsed > 5.0f || !ASC
		|| ASC->HasMatchingGameplayTag(TerPlayerTags::State_InCombat)
		|| ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)
		|| ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Reacting)
		|| ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_GuardStun)
		|| !ITerInteractable::Execute_CanInteract(Target, Player))
	{
		Complete(false);
		return;
	}

#if !UE_BUILD_SHIPPING
	TerAbilityTask_InteractionApproachPrivate::DrawApproachPlan(Player, Target, ApproachPlan, Goal, bFacingOnly, 0.0f);
#endif
	if (bFacingOnly)
	{
		const UTerLockOnComponent* LockOn = Player->FindComponentByClass<UTerLockOnComponent>();
		if (!Movement->IsMovingOnGround() || Player->bUseControllerRotationYaw || (LockOn && LockOn->IsLockedOn()))
		{
			Complete(true);
			return;
		}
		const FVector Facing = Target->GetActorLocation() - Player->GetActorLocation();
		const float DesiredYaw = Facing.IsNearlyZero(0.01f) ? FacingYaw : Facing.Rotation().Yaw;
		FacingYaw = FMath::FixedTurn(FacingYaw, DesiredYaw, 600.0f * DeltaTime);
		Player->SetActorRotation(FRotator(0.0f, FacingYaw, 0.0f));
		if (Elapsed >= 0.3f || FMath::Abs(FMath::FindDeltaAngleDegrees(FacingYaw, DesiredYaw)) <= ApproachPlan.YawAcceptanceDegrees)
		{
			Complete(true);
		}
		return;
	}

	const FVector Location = Player->GetActorLocation();
	const FVector Delta = Goal.GetLocation() - Location;
	const float Distance = Delta.Size2D();
	if (ApproachPlan.Mode == ETerInteractionApproachMode::Points && FMath::Abs(Delta.Z) > 30.0f)
	{
		Complete(false);
		return;
	}
	const float Radius = ApproachPlan.Mode == ETerInteractionApproachMode::Radius
		? ApproachPlan.Radius : ApproachPlan.AcceptanceRadius;
	const bool bAtLocation = ApproachPlan.Mode == ETerInteractionApproachMode::Instant || Distance <= Radius;
	const bool bStopped = Movement->Velocity.SizeSquared() <= FMath::Square(1.0f);
	if (bAtLocation)
	{
		bBraking = true;
	}
	else if (bBraking && bStopped)
	{
		// Let natural braking finish before applying the correction speed.
		bBraking = false;
		bCorrecting = true;
		Movement->SetInteractionApproachSpeed(ApproachPlan.Speeds.CorrectionSpeed);
	}

	FVector Facing = Target->GetActorLocation() - Location;
	float DesiredYaw = Facing.IsNearlyZero(0.01f) ? Player->GetActorRotation().Yaw : Facing.Rotation().Yaw;
	if (ApproachPlan.Mode == ETerInteractionApproachMode::Points)
	{
		DesiredYaw = Goal.Rotator().Yaw;
	}
	if (!bAtLocation && !bBraking && !bCorrecting)
	{
		DesiredYaw = Delta.Rotation().Yaw;
	}
	const float TurnSpeed = bAtLocation || bBraking || bCorrecting
		? ApproachPlan.Speeds.FinalTurnSpeed
		: 180.0f;
	const float CurrentYaw = Player->GetActorRotation().Yaw;
	const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(CurrentYaw, DesiredYaw));
	const bool bCanTurnInPlace = ApproachPlan.Mode == ETerInteractionApproachMode::Points && bAtLocation && bStopped;
	const bool bNeedsTurnInPlace = YawError >= TerAbilityTask_InteractionApproachPrivate::MinTurnInPlaceYawDegrees
		&& YawError > ApproachPlan.YawAcceptanceDegrees;
	const bool bPlayTurnInPlace = bCanTurnInPlace && (bTurningInPlace || bNeedsTurnInPlace);

	const float Yaw = FMath::FixedTurn(CurrentYaw, DesiredYaw, TurnSpeed * DeltaTime);
	Player->SetActorRotation(FRotator(0.0f, Yaw, 0.0f));

	if (bPlayTurnInPlace)
	{
		bTurningInPlace = true;
		Movement->SetGASPCharacterTurnInPlace(Yaw, DesiredYaw, TurnSpeed);
	}
	else if (bTurningInPlace)
	{
		bTurningInPlace = false;
		Movement->ClearGASPCharacterTurnInPlace();
	}

	if (bAtLocation || bBraking)
	{
		Player->ConsumeMovementInputVector();
		Movement->SetInteractionApproachInput(FVector::ZeroVector);
		StalledTime = 0.0f;
		LastLocation = Location;
		if (bAtLocation && bStopped
			&& FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, DesiredYaw)) <= ApproachPlan.YawAcceptanceDegrees)
		{
			Complete(true);
		}
		return;
	}

	const float RequestedSpeed = bCorrecting ? ApproachPlan.Speeds.CorrectionSpeed : ApproachPlan.Speeds.MoveSpeed;
	const float StalledSpeedThreshold = FMath::Min(5.0f, RequestedSpeed * 0.25f);
	StalledTime = FVector::DistSquared2D(Location, LastLocation) < FMath::Square(StalledSpeedThreshold * DeltaTime)
		? StalledTime + DeltaTime : 0.0f;
	LastLocation = Location;
	if (StalledTime > 0.6f)
	{
		Complete(false);
		return;
	}
	Movement->SetInteractionApproachInput(Delta.GetSafeNormal2D());
	Player->AddMovementInput(Delta.GetSafeNormal2D(), 1.0f, true);
}

void UTerAbilityTask_InteractionApproach::ReleaseMovement(bool bStopMovement)
{
	if (ATerCharacter* Player = Character.Get())
	{
		Player->OnCharacterMovementUpdated.RemoveDynamic(this, &ThisClass::HandleMovementUpdated);
	}
	if (!bOwnsMovement)
	{
		return;
	}
	bOwnsMovement = false;
	if (ATerCharacter* Player = Character.Get())
	{
		Player->ConsumeMovementInputVector();
		UTerCharacterMovementComponent* Movement = Player->GetTerCharacterMovement();
		if (bTurningInPlace)
		{
			bTurningInPlace = false;
			Movement->ClearGASPCharacterTurnInPlace();
		}

		if (bStopMovement)
		{
			Movement->StopMovementImmediately();
		}
		Movement->SetInteractionApproach(false);
		Player->bUseControllerRotationYaw = bPreviousControllerYaw;
	}
}

void UTerAbilityTask_InteractionApproach::HandleMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
	ATerCharacter* Player = Character.Get();
	if (!bFacingOnly || bFinishing || !IsValid(Player))
	{
		return;
	}
	const UTerLockOnComponent* LockOn = Player->FindComponentByClass<UTerLockOnComponent>();
	if (!Player->GetTerCharacterMovement()->IsMovingOnGround()
		|| Player->bUseControllerRotationYaw || (LockOn && LockOn->IsLockedOn()))
	{
		return;
	}
	// CMC has finished its movement rotation. Preserve only this task's bounded facing adjustment.
	Player->SetActorRotation(FRotator(0.0f, FacingYaw, 0.0f));
}

void UTerAbilityTask_InteractionApproach::Complete(bool bSucceeded)
{
	if (bFinishing)
	{
		return;
	}
	bFinishing = true;
	ReleaseMovement(!bSucceeded);
	if (ShouldBroadcastAbilityTaskDelegates())
	{
		Finished.Broadcast(bSucceeded);
	}
	EndTask();
}

void UTerAbilityTask_InteractionApproach::OnDestroy(bool bInOwnerFinished)
{
	ReleaseMovement(true);
	Super::OnDestroy(bInOwnerFinished);
}
