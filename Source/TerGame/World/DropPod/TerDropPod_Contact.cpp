#include "World/DropPod/TerDropPod.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/TerCharacter.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Physics/TerPhysics.h"
#include "TerLogChannels.h"
#include "World/DropPod/TerDropPodDoor.h"

namespace TerDropPod_ContactPrivate
{
	const FName EnemyAttackProfile(TEXT("EnemyAttack"));

	bool IsLivePlayer(const ATerCharacter* Player)
	{
		if (!IsValid(Player) || Player->IsActorBeingDestroyed())
		{
			return false;
		}

		const UAbilitySystemComponent* ASC = Player->GetAbilitySystemComponent();
		return IsValid(ASC) && !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead);
	}
}

const FName ATerDropPod::DoorHitboxComponentTag(TEXT("DropPodDoorHitbox"));

void ATerDropPod::HandleLanded(const FGameplayEventData* Payload)
{
	const uint64 Generation = AppearanceGeneration;
	if (bLandedHandled || Phase != EAppearancePhase::Playing || !IsCurrent(Generation))
	{
		return;
	}

	bLandedHandled = true;
	SetActorEnableCollision(true);
	if (Phase != EAppearancePhase::Playing || !IsCurrent(Generation))
	{
		return;
	}

	const FVector Center = GetActorLocation();
	const bool bHasLandingRadius = FMath::IsFinite(LandingRadius) && LandingRadius > 0.0f;
	if (bHasLandingRadius)
	{
		TArray<FHitResult> Hits;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(DropPodLandingHit), false, this);
		GetWorld()->SweepMultiByProfile(Hits, Center, Center, FQuat::Identity,
			TerDropPod_ContactPrivate::EnemyAttackProfile, FCollisionShape::MakeSphere(LandingRadius), Query);

		for (const FHitResult& Hit : Hits)
		{
			ATerCharacter* Player = Cast<ATerCharacter>(Hit.GetActor());
			if (!TerDropPod_ContactPrivate::IsLivePlayer(Player))
			{
				continue;
			}

			FTerCombatHitDispatchParams Params;
			Params.SourceAbilitySystem = GetAbilitySystemComponent();
			Params.Target = Player;
			Params.HitResult = Hit;
			Params.HitId = TEXT("DropPodLanding");
			Params.AttackDirection = (Player->GetActorLocation() - Center).GetSafeNormal2D();
			Params.bCanBeGuarded = true;
			Params.PoiseDamage = LandingPoiseDamage;
			Params.ReactionStage = TerCombatGameplayTags::Reaction_Falldown_GuardKnockback;
			FTerCombatHitDispatcher::Dispatch(Params);
			if (Phase != EAppearancePhase::Playing || !IsCurrent(Generation))
			{
				return;
			}

			break;
		}
	}

	if (!ResolvePlacementOverlaps(*this, Generation, true))
	{
		return;
	}

	if (!bHasLandingRadius || !FMath::IsFinite(EnemyPushDistance) || EnemyPushDistance <= 0.0f ||
		!FMath::IsFinite(EnemyPushDuration) || EnemyPushDuration <= 0.0f)
	{
		return;
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(DropPodLandingEnemies), false, this);
	for (const TWeakObjectPtr<ACharacter>& Summon : SpawnedSummons)
	{
		if (const ACharacter* Enemy = Summon.Get())
		{
			Query.AddIgnoredActor(Enemy);
		}
	}

	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity,
		FCollisionObjectQueryParams(TerObjectType::Enemy), FCollisionShape::MakeSphere(LandingRadius), Query);

	TSet<ACharacter*> PushedEnemies;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		ACharacter* Enemy = Cast<ACharacter>(Overlap.GetActor());
		if (!IsValid(Enemy) || Enemy->IsActorBeingDestroyed() ||
			Overlap.GetComponent() != Enemy->GetCapsuleComponent() || PushedEnemies.Contains(Enemy))
		{
			continue;
		}

		const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Enemy);
		UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
		if (!IsValid(Movement) || Movement->MovementMode == MOVE_None ||
			(ASC && (ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead) ||
				ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))))
		{
			continue;
		}

		PushedEnemies.Add(Enemy);
		const FVector Start = Enemy->GetActorLocation();
		const FVector Outward = (Start - Center).GetSafeNormal2D(UE_SMALL_NUMBER, GetActorForwardVector().GetSafeNormal2D());
		TSharedPtr<FRootMotionSource_MoveToForce> Push = MakeShared<FRootMotionSource_MoveToForce>();
		Push->InstanceName = TEXT("DropPodLandingPush");
		Push->AccumulateMode = ERootMotionAccumulateMode::Override;
		Push->Priority = 900;
		Push->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
		Push->StartLocation = Start;
		Push->TargetLocation = Start + Outward * EnemyPushDistance;
		Push->Duration = EnemyPushDuration;
		Push->bRestrictSpeedToExpected = true;
		Push->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
		Push->FinishVelocityParams.ClampVelocity = 0.0f;
		Movement->ApplyRootMotionSource(Push);
		if (Phase != EAppearancePhase::Playing || !IsCurrent(Generation))
		{
			return;
		}
	}
}

void ATerDropPod::HandleDoorBlast(const FGameplayEventData* Payload)
{
	if (bDoorBlastHandled || Phase != EAppearancePhase::Playing || !IsCurrent(AppearanceGeneration))
	{
		return;
	}

	bDoorBlastHandled = true;
	CreateDetachedDoor(true);
}

void ATerDropPod::CreateDetachedDoor(bool bLaunch)
{
	if (!HasAuthority() || LaunchedDoor.IsValid() || !FMath::IsFinite(DoorHitWindow) || DoorHitWindow <= 0.0f)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || (bLaunch && (DoorLaunchVelocity.ContainsNaN() || DoorSpinDegreesPerSecond.ContainsNaN() ||
		!FMath::IsFinite(DoorCheckInterval) || DoorCheckInterval <= 0.0f)))
	{
		return;
	}

	TInlineComponentArray<UBoxComponent*> Boxes(this);
	UBoxComponent* Hitbox = nullptr;
	for (UBoxComponent* Box : Boxes)
	{
		if (IsValid(Box) && Box->ComponentHasTag(DoorHitboxComponentTag))
		{
			if (Hitbox)
			{
				Hitbox = nullptr;
				break;
			}

			Hitbox = Box;
		}
	}

	UStaticMeshComponent* SourceMesh = Hitbox ? Cast<UStaticMeshComponent>(Hitbox->GetAttachParent()) : nullptr;
	if (!IsValid(SourceMesh) || !SourceMesh->GetStaticMesh())
	{
		UE_LOG(LogTer, Warning, TEXT("Drop pod %s requires one tagged door hitbox attached to the door mesh."), *GetPathName());
		return;
	}

	const FTransform HitboxRelative = Hitbox->GetComponentTransform().GetRelativeTransform(SourceMesh->GetComponentTransform());
	const FTransform DoorTransform = bLaunch ? Hitbox->GetComponentTransform() : HitboxRelative * DoorRestTransform * GetActorTransform();
	ATerDropPodDoor* Door = World->SpawnActorDeferred<ATerDropPodDoor>(ATerDropPodDoor::StaticClass(),
		DoorTransform, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!IsValid(Door))
	{
		return;
	}

	Door->Initialize(*this, *SourceMesh, *Hitbox);
	Door->FinishSpawning(DoorTransform);
	if (!Door->Start(bLaunch))
	{
		Door->Destroy();
		UE_LOG(LogTer, Warning, TEXT("Drop pod %s could not create a physics body for its door."), *GetPathName());
		return;
	}

	LaunchedDoor = Door;
	DoorCheckTimer = Door->AttackTimer;
	AttachedDoor = SourceMesh;
	HideAttachedDoor();
}

void ATerDropPod::HideAttachedDoor() const
{
	if (UStaticMeshComponent* Door = AttachedDoor.Get())
	{
		Door->SetCanEverAffectNavigation(false);
		Door->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Door->SetHiddenInGame(true, false);
		Door->SetVisibility(false, false);
	}
}
