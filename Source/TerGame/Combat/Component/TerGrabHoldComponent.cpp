#include "Combat/Component/TerGrabHoldComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Boss/TerBossGameplayTags.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Player/TerPlayerTags.h"
#include "TimerManager.h"

UTerGrabHoldComponent::UTerGrabHoldComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	const FGameplayTag Actions[] = {
		TerPlayerTags::State_Action_Attack, TerPlayerTags::State_Action_ChargeInput,
		TerPlayerTags::State_Action_Charge, TerPlayerTags::State_Action_Dash,
		TerPlayerTags::State_Action_Guard, TerPlayerTags::State_Action_Interact,
		TerPlayerTags::State_Action_UseItem, TerPlayerTags::State_Action_Rest,
		TerPlayerTags::State_Action_Ride, TerPlayerTags::State_Action_Portal
	};
	for (const FGameplayTag Tag : Actions) { BlockedActions.AddTag(Tag); }
}

ACharacter* UTerGrabHoldComponent::GetCapturedCharacter() const
{
	return CapturedCharacter.Get();
}

bool UTerGrabHoldComponent::Capture(ACharacter* Player, USceneComponent* Anchor, FName Socket,
	FVector RelativeLocation, FRotator RelativeRotation, float MaxDuration)
{
	if (bHolding || !IsValid(Player) || !IsValid(GetOwner()) || !GetOwner()->HasAuthority()
		|| Player == GetOwner() || !IsValid(Anchor) || Anchor->GetOwner() != GetOwner()
		|| !Anchor->IsRegistered() || (!Socket.IsNone() && !Anchor->DoesSocketExist(Socket))
		|| !GetWorld() || !FMath::IsFinite(MaxDuration) || MaxDuration <= 0.0f
		|| Player->GetRootComponent()->GetAttachParent()) { return false; }
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
	if (!ASC || ASC->GetAvatarActor() != Player) { return false; }
	const FGameplayTag InvalidStates[] = {
		TerPlayerTags::State_Grabbed, TerCombatGameplayTags::State_Dead,
		TerCombatGameplayTags::State_DodgeInvulnerable, TerCombatGameplayTags::State_Reacting,
		TerPlayerTags::State_Action_Ride, TerPlayerTags::State_Action_Rest, TerPlayerTags::State_Action_Portal
	};
	for (const FGameplayTag Tag : InvalidStates)
	{
		if (ASC->HasMatchingGameplayTag(Tag)) { return false; }
	}
	UAbilitySystemComponent* OwnerASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	if (OwnerASC && (OwnerASC->HasMatchingGameplayTag(BossGameplayTags::State_Dead)
		|| OwnerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))) { return false; }

	CapturedCharacter = Player;
	HoldAnchor = Anchor;
	PlayerASC = ASC;
	CaptorASC = OwnerASC;
	bHolding = true;
	Player->OnEndPlay.AddUniqueDynamic(this, &ThisClass::HandlePlayerEndPlay);
	PlayerDeadHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).AddUObject(this, &ThisClass::HandleInvalidState);
	PlayerReactionHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Reacting).AddUObject(this, &ThisClass::HandleInvalidState);
	if (OwnerASC)
	{
		CaptorDeadHandle = OwnerASC->RegisterGameplayTagEvent(BossGameplayTags::State_Dead).AddUObject(this, &ThisClass::HandleInvalidState);
		CaptorCombatDeadHandle = OwnerASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).AddUObject(this, &ThisClass::HandleInvalidState);
	}
	ASC->BlockAbilitiesWithTags(BlockedActions);
	bActionBlockOwned = true;
	ASC->AddLooseGameplayTag(TerPlayerTags::State_Grabbed);
	if (UTerPlayerAbilitySystemComponent* PlayerAbilitySystem = Cast<UTerPlayerAbilitySystemComponent>(ASC))
	{
		PlayerAbilitySystem->ResetActionInput();
	}
	ASC->CancelAbilities(&BlockedActions);
	// Cancellation can cause death, destroy actors, or release this hold synchronously.
	if (!bHolding || !IsValid(Player) || !IsValid(Anchor) || !IsValid(GetOwner())) { return false; }

	CaptureLocation = Player->GetActorLocation();
	PreviousCollision = Player->GetCapsuleComponent()->GetCollisionEnabled();
	bPreviousControllerYaw = Player->bUseControllerRotationYaw;
	bPreviousAbsoluteRotation = Player->GetRootComponent()->IsUsingAbsoluteRotation();
	const FRotator CaptureFacing(0, (GetOwner()->GetActorLocation() - CaptureLocation).Rotation().Yaw, 0);
	bMovementLocked = true;
	Player->bUseControllerRotationYaw = false;
	Player->ConsumeMovementInputVector();
	Player->GetCharacterMovement()->StopMovementImmediately();
	Player->GetCharacterMovement()->DisableMovement();
	Player->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LockedController = Player->GetController();
	if (AController* Controller = LockedController.Get())
	{
		Controller->SetIgnoreMoveInput(true);
		Controller->SetIgnoreLookInput(true);
		bInputLocked = true;
	}
	bAttached = Player->AttachToComponent(Anchor, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Socket);
	if (!bAttached)
	{
		Release();
		return false;
	}
	// Preserve player world scale even when the boss mesh is scaled.
	Player->GetRootComponent()->SetRelativeLocationAndRotation(RelativeLocation, RelativeRotation);
	// Carry position with the wrist, but keep the capsule/mesh offset upright as the claw lifts.
	Player->GetRootComponent()->SetUsingAbsoluteRotation(true);
	Player->GetRootComponent()->SetWorldRotation(CaptureFacing + RelativeRotation);
	GetWorld()->GetTimerManager().SetTimer(HoldTimeout, this, &ThisClass::Release, MaxDuration, false);
	return true;
}

void UTerGrabHoldComponent::Release()
{
	if (!bHolding) { return; }
	bHolding = false;
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(HoldTimeout); }
	UAbilitySystemComponent* ASC = PlayerASC.Get();
	if (ASC)
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).Remove(PlayerDeadHandle);
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Reacting).Remove(PlayerReactionHandle);
	}
	if (UAbilitySystemComponent* OwnerASC = CaptorASC.Get())
	{
		OwnerASC->RegisterGameplayTagEvent(BossGameplayTags::State_Dead).Remove(CaptorDeadHandle);
		OwnerASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead).Remove(CaptorCombatDeadHandle);
	}
	if (ACharacter* Player = CapturedCharacter.Get())
	{
		Player->OnEndPlay.RemoveDynamic(this, &ThisClass::HandlePlayerEndPlay);
		if (bAttached && Player->GetRootComponent()->GetAttachParent() == HoldAnchor.Get())
		{
			Player->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		}
		if (bMovementLocked)
		{
			Player->GetRootComponent()->SetUsingAbsoluteRotation(bPreviousAbsoluteRotation);
			Player->bUseControllerRotationYaw = bPreviousControllerYaw;
			Player->GetCapsuleComponent()->SetCollisionEnabled(PreviousCollision);
			if (ASC && !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
			{
				FRotator Upright(0, Player->GetActorRotation().Yaw, 0);
				FVector Location = Player->GetActorLocation();
				if (UWorld* World = GetWorld(); World && !World->bIsTearingDown)
				{
					// Let go where the claw is (the player then falls); step away from the captor's body when
					// the capsule overlaps it. The capture spot is only the last resort (it was a visible teleport).
					const FVector Held = Location;
					const FVector Away = GetOwner()
						? (Held - GetOwner()->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
					bool bFound = World->FindTeleportSpot(Player, Location, Upright);
					for (const float Step : {150.0f, 300.0f})
					{
						if (bFound || Away.IsNearlyZero()) { break; }
						Location = Held + Away * Step;
						bFound = World->FindTeleportSpot(Player, Location, Upright);
					}
					if (!bFound)
					{
						Location = CaptureLocation;
						World->FindTeleportSpot(Player, Location, Upright);
					}
				}
				Player->SetActorLocationAndRotation(Location, Upright, false, nullptr, ETeleportType::TeleportPhysics);
				if (Player->GetCharacterMovement()->MovementMode == MOVE_None)
				{
					Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
				}
			}
		}
	}
	if (bInputLocked)
	{
		if (AController* Controller = LockedController.Get())
		{
			Controller->SetIgnoreMoveInput(false);
			Controller->SetIgnoreLookInput(false);
		}
	}
	if (ASC && bActionBlockOwned)
	{
		ASC->UnBlockAbilitiesWithTags(BlockedActions);
		ASC->RemoveLooseGameplayTag(TerPlayerTags::State_Grabbed);
	}
	bActionBlockOwned = bMovementLocked = bInputLocked = bAttached = false;
	CapturedCharacter.Reset();
	HoldAnchor.Reset();
	LockedController.Reset();
	PlayerASC.Reset();
	CaptorASC.Reset();
	OnReleased.Broadcast();
}

void UTerGrabHoldComponent::HandleInvalidState(FGameplayTag Tag, int32 Count)
{
	if (Count > 0) { Release(); }
}

void UTerGrabHoldComponent::HandlePlayerEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	Release();
}

void UTerGrabHoldComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Release();
	Super::EndPlay(EndPlayReason);
}

void UTerGrabHoldComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	Release();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}
