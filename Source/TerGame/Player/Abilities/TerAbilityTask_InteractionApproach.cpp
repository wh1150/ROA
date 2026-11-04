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

UTerAbilityTask_InteractionApproach* UTerAbilityTask_InteractionApproach::Create(UGameplayAbility* Owner, const FTerInteractionOption& Option)
{
	auto* Task = NewAbilityTask<UTerAbilityTask_InteractionApproach>(Owner);
	Task->ActiveOption = Option;
	return Task;
}

UTerAbilityTask_InteractionApproach* UTerAbilityTask_InteractionApproach::CreateWithGoal(UGameplayAbility* Owner,
	const FTerInteractionOption& Option, const FTransform& FloorGoal, float AcceptanceRadius, float FacingTolerance)
{
	UTerAbilityTask_InteractionApproach* Task = Create(Owner, Option);
	Task->Goal = FloorGoal;
	Task->GoalAcceptanceRadius = FMath::Max(1.0f, AcceptanceRadius);
	Task->GoalFacingTolerance = FMath::Max(0.0f, FacingTolerance);
	Task->bHasGoalOverride = true;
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
	if (!bHasGoalOverride && !ITerInteractable::Execute_RequiresInteractionApproach(Target, Player, ActiveOption))
	{
		Complete(true);
		return;
	}
	UTerCharacterMovementComponent* Movement = Player->GetTerCharacterMovement();
	if (!Movement || Movement->IsInteractionApproaching() || !Movement->IsMovingOnGround()
		|| (!bHasGoalOverride && !ITerInteractable::Execute_TryGetInteractionApproachTransform(Target, Player, ActiveOption, Goal))
		|| Goal.ContainsNaN())
	{
		Complete(false);
		return;
	}
	// Providers author a floor point; CharacterMovement operates on the capsule center.
	Goal.AddToTranslation(FVector(0.0f, 0.0f, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	if (FVector::DistSquared(Player->GetActorLocation(), Goal.GetLocation()) > FMath::Square(500.0f))
	{
		Complete(false);
		return;
	}
	if (UTerLockOnComponent* LockOn = Player->FindComponentByClass<UTerLockOnComponent>()) LockOn->EndLockOn();
	bPreviousControllerYaw = Player->bUseControllerRotationYaw;
	Player->bUseControllerRotationYaw = false;
	Player->ConsumeMovementInputVector();
	Movement->StopMovementImmediately();
	Movement->SetInteractionApproach(true);
	bOwnsMovement = true;
	LastLocation = Player->GetActorLocation();
}

void UTerAbilityTask_InteractionApproach::TickTask(float DeltaTime)
{
	Super::TickTask(DeltaTime);
	if (bFinishing) return;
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
	if (FMath::Abs(Delta.Z) > 30.0f)
	{
		Complete(false);
		return;
	}
	const bool bAtLocation = Distance <= GoalAcceptanceRadius;
	const float DesiredYaw = bAtLocation ? Goal.Rotator().Yaw : Delta.Rotation().Yaw;
	const float Yaw = FMath::FixedTurn(Player->GetActorRotation().Yaw, DesiredYaw, 360.0f * DeltaTime);
	Player->SetActorRotation(FRotator(0.0f, Yaw, 0.0f));
	if (bAtLocation)
	{
		Movement->SetInteractionApproachInput(FVector::ZeroVector);
		Movement->StopMovementImmediately();
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, Goal.Rotator().Yaw)) <= GoalFacingTolerance)
		{
			Complete(true);
		}
		return;
	}
	StalledTime = FVector::DistSquared2D(Location, LastLocation) < FMath::Square(5.0f * DeltaTime) ? StalledTime + DeltaTime : 0.0f;
	LastLocation = Location;
	if (StalledTime > 0.6f)
	{
		Complete(false);
		return;
	}
	Movement->SetInteractionApproachSpeed(FMath::Min(150.0f, Distance / FMath::Max(DeltaTime, 0.001f)));
	Movement->SetInteractionApproachInput(Delta.GetSafeNormal2D());
	Player->AddMovementInput(Delta.GetSafeNormal2D(), 1.0f, true);
}

void UTerAbilityTask_InteractionApproach::ReleaseMovement()
{
	if (!bOwnsMovement) return;
	bOwnsMovement = false;
	if (ATerCharacter* Player = Character.Get())
	{
		Player->ConsumeMovementInputVector();
		Player->GetTerCharacterMovement()->StopMovementImmediately();
		Player->GetTerCharacterMovement()->SetInteractionApproach(false);
		Player->bUseControllerRotationYaw = bPreviousControllerYaw;
	}
}

void UTerAbilityTask_InteractionApproach::Complete(bool bSucceeded)
{
	if (bFinishing) return;
	bFinishing = true;
	ReleaseMovement();
	if (ShouldBroadcastAbilityTaskDelegates()) Finished.Broadcast(bSucceeded);
	EndTask();
}

void UTerAbilityTask_InteractionApproach::OnDestroy(bool bInOwnerFinished)
{
	ReleaseMovement();
	Super::OnDestroy(bInOwnerFinished);
}
