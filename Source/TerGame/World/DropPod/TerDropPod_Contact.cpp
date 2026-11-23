#include "World/DropPod/TerDropPod.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/TerCharacter.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Physics/TerPhysics.h"
#include "TerLogChannels.h"
#include "TimerManager.h"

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
	const uint64 Generation = AppearanceGeneration;
	if (bDoorBlastHandled || Phase != EAppearancePhase::Playing || !IsCurrent(Generation))
	{
		return;
	}

	bDoorBlastHandled = true;
	if (!FMath::IsFinite(DoorHitWindow) || DoorHitWindow <= 0.0f ||
		!FMath::IsFinite(DoorCheckInterval) || DoorCheckInterval <= 0.0f)
	{
		return;
	}

	TInlineComponentArray<UBoxComponent*> Boxes(this);
	UBoxComponent* Hitbox = nullptr;
	for (UBoxComponent* Box : Boxes)
	{
		if (!IsValid(Box) || !Box->ComponentHasTag(DoorHitboxComponentTag))
		{
			continue;
		}

		if (Hitbox)
		{
			Hitbox = nullptr;
			break;
		}

		Hitbox = Box;
	}

	if (!Hitbox)
	{
		UE_LOG(LogTer, Warning, TEXT("Drop pod %s requires one box with component tag %s."),
			*GetPathName(), *DoorHitboxComponentTag.ToString());
		return;
	}

	DoorHitbox = Hitbox;
	PreviousDoorTransform = Hitbox->GetComponentTransform();
	PreviousDoorSampleTime = GetWorld()->GetTimeSeconds();
	DoorHitDeadline = PreviousDoorSampleTime + DoorHitWindow;

	FTimerManagerTimerParameters TimerParameters;
	TimerParameters.bLoop = true;
	TimerParameters.bMaxOncePerFrame = true;
	GetWorldTimerManager().SetTimer(DoorCheckTimer, FTimerDelegate::CreateUObject(this, &ThisClass::CheckDoorBlast, Generation),
		FMath::Min(DoorCheckInterval, DoorHitWindow), TimerParameters);
}

void ATerDropPod::CheckDoorBlast(uint64 Generation)
{
	const UBoxComponent* Hitbox = DoorHitbox.Get();
	if (!Hitbox || Phase != EAppearancePhase::Playing || !IsCurrent(Generation))
	{
		StopDoorBlast();
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const double SampleTime = FMath::Min(Now, DoorHitDeadline);
	if (SampleTime <= PreviousDoorSampleTime)
	{
		return;
	}

	const FTransform Start = PreviousDoorTransform;
	const FTransform Current = Hitbox->GetComponentTransform();
	FTransform End = Current;
	const bool bExpired = Now >= DoorHitDeadline;
	if (Now > DoorHitDeadline)
	{
		const float Fraction = static_cast<float>((SampleTime - PreviousDoorSampleTime) / (Now - PreviousDoorSampleTime));
		End.Blend(Start, Current, Fraction);
	}

	PreviousDoorTransform = End;
	PreviousDoorSampleTime = SampleTime;
	if (bExpired)
	{
		StopDoorBlast();
	}

	// A box sweep uses a fixed rotation. Subdivide turns while sweeping the full translation.
	const double Angle = Start.GetRotation().AngularDistance(End.GetRotation());
	const int32 Segments = FMath::Clamp(FMath::CeilToInt(Angle / FMath::DegreesToRadians(15.0)), 1, 12);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(DropPodDoorBlast), false, this);
	const FVector BoxExtent = Hitbox->GetUnscaledBoxExtent();
	TArray<FHitResult> Hits;
	for (int32 Index = 0; Index < Segments; ++Index)
	{
		FTransform SegmentStart;
		FTransform SegmentEnd;
		SegmentStart.Blend(Start, End, static_cast<float>(Index) / Segments);
		SegmentEnd.Blend(Start, End, static_cast<float>(Index + 1) / Segments);
		const FVector StartLocation = SegmentStart.GetLocation();
		const FVector EndLocation = SegmentEnd.GetLocation();
		const FVector Extent = BoxExtent * SegmentEnd.GetScale3D().GetAbs();
		if (Extent.GetMin() <= UE_SMALL_NUMBER)
		{
			continue;
		}

		GetWorld()->SweepMultiByProfile(Hits, StartLocation, EndLocation, SegmentEnd.GetRotation(),
			TerDropPod_ContactPrivate::EnemyAttackProfile, FCollisionShape::MakeBox(Extent), Query);
		for (const FHitResult& Hit : Hits)
		{
			ATerCharacter* Player = Cast<ATerCharacter>(Hit.GetActor());
			if (!TerDropPod_ContactPrivate::IsLivePlayer(Player))
			{
				continue;
			}

			const FVector PlayerLocation = Player->GetActorLocation();
			const FVector LocalContact = SegmentEnd.InverseTransformPosition(PlayerLocation).BoundToBox(-BoxExtent, BoxExtent);
			const FVector DoorMotion = SegmentEnd.TransformPosition(LocalContact) - SegmentStart.TransformPosition(LocalContact);
			constexpr double MinDoorHorizontalMotion = 1.0;
			FVector AttackDirection = DoorMotion.GetSafeNormal();
			if (DoorMotion.SizeSquared2D() < FMath::Square(MinDoorHorizontalMotion))
			{
				const FVector DoorCenterAtHit = FMath::Lerp(StartLocation, EndLocation, Hit.Time);
				AttackDirection = (PlayerLocation - DoorCenterAtHit).GetSafeNormal2D();
			}

			StopDoorBlast();

			FTerCombatHitDispatchParams Params;
			Params.SourceAbilitySystem = GetAbilitySystemComponent();
			Params.Target = Player;
			Params.HitResult = Hit;
			Params.HitId = TEXT("DropPodDoorBlast");
			Params.AttackDirection = AttackDirection;
			Params.FixedDamage = DoorDamage;
			Params.PoiseDamage = DoorPoiseDamage;
			Params.ReactionStage = DoorReactionStage;
			Params.bCanBeGuarded = bDoorCanBeGuarded;
			FTerCombatHitDispatcher::Dispatch(Params);
			if (Phase != EAppearancePhase::Playing || !IsCurrent(Generation))
			{
				return;
			}

			return;
		}
	}
}

void ATerDropPod::StopDoorBlast()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DoorCheckTimer);
	}

	DoorHitbox.Reset();
}
