#include "Player/Abilities/TerAbilityTask_InteractionApproach.h"

#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Interaction/TerInteractable.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Component/TerLockOnComponent.h"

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
	if (!IsValid(Player) || !IsValid(Target) || !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass()))
	{
		Complete(false);
		return;
	}
	UTerCharacterMovementComponent* Movement = Player->GetTerCharacterMovement();
	if (!Movement || Movement->IsInteractionApproaching() || !Movement->IsMovingOnGround()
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

	if (UTerLockOnComponent* LockOn = Player->FindComponentByClass<UTerLockOnComponent>())
	{
		LockOn->EndLockOn();
	}
	bPreviousControllerYaw = Player->bUseControllerRotationYaw;
	Player->bUseControllerRotationYaw = false;
	Player->ConsumeMovementInputVector();
	Movement->SetInteractionApproach(true);
	bOwnsMovement = true;
	LastLocation = Player->GetActorLocation();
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
		|| !Movement->IsMovingOnGround() || Elapsed > 5.0f || !ASC
		|| ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)
		|| ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Reacting)
		|| ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_GuardStun)
		|| !ITerInteractable::Execute_CanInteract(Target, Player))
	{
		Complete(false);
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
		// Resume only after natural braking ends, so reducing the correction speed cannot clamp a moving capsule.
		bBraking = false;
		bCorrecting = true;
	}

	FVector Facing = Target->GetActorLocation() - Location;
	float DesiredYaw = Facing.IsNearlyZero(0.01f) ? Player->GetActorRotation().Yaw : Facing.Rotation().Yaw;
	if (ApproachPlan.Mode == ETerInteractionApproachMode::Points)
	{
		DesiredYaw = Goal.Rotator().Yaw;
	}
	if (!bAtLocation && !bBraking)
	{
		DesiredYaw = Delta.Rotation().Yaw;
	}
	const float TurnSpeed = bAtLocation || bBraking ? 90.0f : 180.0f;
	const float Yaw = FMath::FixedTurn(Player->GetActorRotation().Yaw, DesiredYaw, TurnSpeed * DeltaTime);
	Player->SetActorRotation(FRotator(0.0f, Yaw, 0.0f));

	if (bAtLocation || bBraking)
	{
		Player->ConsumeMovementInputVector();
		Movement->SetInteractionApproachInput(FVector::ZeroVector);
		StalledTime = 0.0f;
		LastLocation = Location;
		if (bAtLocation && bStopped && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, DesiredYaw)) <= 10.0f)
		{
			Complete(true);
		}
		return;
	}

	StalledTime = FVector::DistSquared2D(Location, LastLocation) < FMath::Square(5.0f * DeltaTime)
		? StalledTime + DeltaTime : 0.0f;
	LastLocation = Location;
	if (StalledTime > 0.6f)
	{
		Complete(false);
		return;
	}
	Movement->SetInteractionApproachSpeed(bCorrecting ? 20.0f : 150.0f);
	Movement->SetInteractionApproachInput(Delta.GetSafeNormal2D());
	Player->AddMovementInput(Delta.GetSafeNormal2D(), 1.0f, true);
}

void UTerAbilityTask_InteractionApproach::ReleaseMovement(bool bStopMovement)
{
	if (!bOwnsMovement)
	{
		return;
	}
	bOwnsMovement = false;
	if (ATerCharacter* Player = Character.Get())
	{
		Player->ConsumeMovementInputVector();
		UTerCharacterMovementComponent* Movement = Player->GetTerCharacterMovement();
		if (bStopMovement)
		{
			Movement->StopMovementImmediately();
		}
		Movement->SetInteractionApproach(false);
		Player->bUseControllerRotationYaw = bPreviousControllerYaw;
	}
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
