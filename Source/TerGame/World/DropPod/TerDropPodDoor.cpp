#include "World/DropPod/TerDropPodDoor.h"

#include "AbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Physics/TerPhysics.h"
#include "TimerManager.h"
#include "World/DropPod/TerDropPod.h"

namespace TerDropPodDoorPrivate
{
	const FName EnemyAttackProfile(TEXT("EnemyAttack"));
	const FName HitId(TEXT("DropPodDoorBlast"));
	// Until RestCheckDuration the door settles only on a floor and clear of characters; after it, on a floor even if a
	// character overlaps it.
	constexpr double RestCheckDuration = 8.0;
	// A door still moving at this point settles where it is.
	constexpr double ForceSettleDuration = 20.0;
}

ATerDropPodDoor::ATerDropPodDoor()
{
	PrimaryActorTick.bCanEverTick = false;
	Collision = CreateDefaultSubobject<UBoxComponent>(TEXT("DoorCollision"));
	SetRootComponent(Collision);
	Collision->SetMobility(EComponentMobility::Movable);
	Collision->SetCanEverAffectNavigation(false);
	Collision->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Collision->SetCollisionObjectType(ECC_PhysicsBody);
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
	Collision->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Block);
	Collision->SetCollisionResponseToChannel(TerObjectType::Enemy, ECR_Block);
	Collision->SetUseCCD(true);
	Collision->SetAngularDamping(0.65f);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh"));
	Mesh->SetupAttachment(Collision);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ATerDropPodDoor::Initialize(ATerDropPod& Source, const UStaticMeshComponent& SourceMesh, const UBoxComponent& Hitbox)
{
	Pod = &Source;
	Collision->SetBoxExtent(Hitbox.GetUnscaledBoxExtent());
	Mesh->SetRelativeTransform(SourceMesh.GetComponentTransform().GetRelativeTransform(Hitbox.GetComponentTransform()));
	Mesh->SetStaticMesh(SourceMesh.GetStaticMesh());
	for (int32 Index = 0; Index < SourceMesh.GetNumMaterials(); ++Index)
	{
		Mesh->SetMaterial(Index, SourceMesh.GetMaterial(Index));
	}
}

bool ATerDropPodDoor::Start(bool bLaunch)
{
	const ATerDropPod* Source = Pod.Get();
	if (!IsValid(Source) || !Collision->HasValidPhysicsState())
	{
		return false;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	RestDeadline = Now + TerDropPodDoorPrivate::RestCheckDuration;
	ForceSettleDeadline = Now + TerDropPodDoorPrivate::ForceSettleDuration;
	if (bLaunch)
	{
		Collision->SetSimulatePhysics(true);
		if (!Collision->IsSimulatingPhysics())
		{
			return false;
		}

		const FQuat LaunchRotation = Source->GetActorQuat();
		Collision->SetPhysicsLinearVelocity(LaunchRotation.RotateVector(Source->DoorLaunchVelocity));
		Collision->SetPhysicsAngularVelocityInDegrees(LaunchRotation.RotateVector(Source->DoorSpinDegreesPerSecond));

		PreviousHitboxTransform = GetActorTransform();
		PreviousSampleTime = Now;
		AttackDeadline = Now + Source->DoorHitWindow;

		FTimerManagerTimerParameters TimerParameters;
		TimerParameters.bLoop = true;
		TimerParameters.bMaxOncePerFrame = true;
		const float SampleInterval = FMath::Min(Source->DoorCheckInterval, Source->DoorHitWindow);
		GetWorldTimerManager().SetTimer(AttackTimer, this, &ThisClass::SampleAttack, SampleInterval, TimerParameters);
	}

	GetWorldTimerManager().SetTimer(RestTimer, this, &ThisClass::TrySettle, 0.15f, true, bLaunch ? 0.3f : 0.0f);
	return true;
}

void ATerDropPodDoor::SampleAttack()
{
	const ATerDropPod* Source = Pod.Get();
	if (!IsValid(Source) || Source->IsActorBeingDestroyed())
	{
		GetWorldTimerManager().ClearTimer(AttackTimer);
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const double SampleTime = FMath::Min(Now, AttackDeadline);
	if (SampleTime <= PreviousSampleTime)
	{
		return;
	}

	const FTransform Start = PreviousHitboxTransform;
	const FTransform Current = GetActorTransform();
	FTransform End = Current;
	if (Now >= AttackDeadline)
	{
		const float Fraction = static_cast<float>((SampleTime - PreviousSampleTime) / (Now - PreviousSampleTime));
		End.Blend(Start, Current, Fraction);
		GetWorldTimerManager().ClearTimer(AttackTimer);
	}

	PreviousHitboxTransform = End;
	PreviousSampleTime = SampleTime;

	// A box sweep has fixed orientation. Sample the rotating door along its full travel.
	const double Angle = Start.GetRotation().AngularDistance(End.GetRotation());
	const int32 Segments = FMath::Clamp(FMath::CeilToInt(Angle / FMath::DegreesToRadians(15.0)), 1, 12);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DropPodDoorAttack), false, this);
	Query.AddIgnoredActor(Source);
	const FVector BoxExtent = Collision->GetUnscaledBoxExtent();
	TArray<FHitResult> Hits;
	for (int32 Index = 0; Index < Segments; ++Index)
	{
		FTransform SegmentStart;
		FTransform SegmentEnd;
		SegmentStart.Blend(Start, End, static_cast<float>(Index) / Segments);
		SegmentEnd.Blend(Start, End, static_cast<float>(Index + 1) / Segments);
		const FVector Extent = BoxExtent * SegmentEnd.GetScale3D().GetAbs();
		if (Extent.GetMin() <= UE_SMALL_NUMBER)
		{
			continue;
		}

		GetWorld()->SweepMultiByProfile(Hits, SegmentStart.GetLocation(), SegmentEnd.GetLocation(),
			SegmentEnd.GetRotation(), TerDropPodDoorPrivate::EnemyAttackProfile, FCollisionShape::MakeBox(Extent), Query);
		for (const FHitResult& Hit : Hits)
		{
			ATerCharacter* Player = Cast<ATerCharacter>(Hit.GetActor());
			const UAbilitySystemComponent* PlayerASC = Player ? Player->GetAbilitySystemComponent() : nullptr;
			if (!IsValid(PlayerASC) || Player->IsActorBeingDestroyed() ||
				PlayerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
			{
				continue;
			}

			GetWorldTimerManager().ClearTimer(AttackTimer);
			ResolveContact(*Player, Hit, SegmentStart, SegmentEnd);
			return;
		}
	}
}

void ATerDropPodDoor::ResolveContact(ATerCharacter& Player, const FHitResult& Hit, const FTransform& Start, const FTransform& End)
{
	const ATerDropPod* Source = Pod.Get();
	const FVector PlayerLocation = Player.GetActorLocation();
	const FVector BoxExtent = Collision->GetUnscaledBoxExtent();
	const FVector LocalContact = End.InverseTransformPosition(PlayerLocation).BoundToBox(-BoxExtent, BoxExtent);
	const FVector Motion = End.TransformPosition(LocalContact) - Start.TransformPosition(LocalContact);
	const FVector DoorCenterAtHit = FMath::Lerp(Start.GetLocation(), End.GetLocation(), Hit.Time);
	FVector AttackDirection = Motion.GetSafeNormal();
	if (Motion.SizeSquared2D() < 1.0)
	{
		AttackDirection = (PlayerLocation - DoorCenterAtHit).GetSafeNormal2D();
	}

	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = Source->GetAbilitySystemComponent();
	Params.SourceObject = this;
	Params.Target = &Player;
	Params.HitResult = Hit;
	Params.HitId = TerDropPodDoorPrivate::HitId;
	Params.AttackDirection = AttackDirection;
	Params.AttackOrigin = Start.GetLocation();
	if (FVector::DistSquared2D(Start.GetLocation(), PlayerLocation) < 1.0)
	{
		Params.AttackOrigin = PlayerLocation - 10.0 * AttackDirection.GetSafeNormal2D();
	}
	Params.FixedDamage = Source->DoorDamage;
	Params.PoiseDamage = Source->DoorPoiseDamage;
	Params.ReactionStage = Source->DoorReactionStage;
	Params.bCanBeGuarded = Source->bDoorCanBeGuarded;

	bool bPerfectGuard = false;
	const TWeakObjectPtr<UTerDamageReceiverComponent> Receiver = Player.FindComponentByClass<UTerDamageReceiverComponent>();
	FDelegateHandle ResolvedHandle;
	if (Receiver.IsValid())
	{
		ResolvedHandle = Receiver->OnCombatResolved.AddLambda([this, &bPerfectGuard](
			const FTerGameplayEffectContext& Context, const FTerCombatHitData& Data, const FTerDamageResolution& Resolution)
		{
			if (Context.GetSourceObject() == this && Data.GetHitId() == TerDropPodDoorPrivate::HitId)
			{
				bPerfectGuard = Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard;
			}
		});
	}

	FTerCombatHitDispatcher::Dispatch(Params);
	if (Receiver.IsValid())
	{
		Receiver->OnCombatResolved.Remove(ResolvedHandle);
	}

	if (bPerfectGuard && !IsActorBeingDestroyed() && Collision->IsSimulatingPhysics())
	{
		const FVector Velocity = Collision->GetPhysicsLinearVelocity();
		const FVector ReturnDirection = (-AttackDirection).GetSafeNormal2D(UE_SMALL_NUMBER, -Velocity.GetSafeNormal2D());
		const double ReturnSpeed = FMath::Max(850.0, Velocity.Size2D() * 0.75);
		Collision->SetPhysicsLinearVelocity(ReturnDirection * ReturnSpeed + FVector::UpVector * 390.0);
		Collision->SetPhysicsAngularVelocityInDegrees(-Collision->GetPhysicsAngularVelocityInDegrees());
	}
}

void ATerDropPodDoor::TrySettle()
{
	// While the door still simulates, characters push it around (character movement applies forces to simulated
	// bodies), so it must stop simulating as soon as it is at rest.
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= ForceSettleDeadline)
	{
		Settle();
		return;
	}

	const bool bSimulating = Collision->IsSimulatingPhysics();
	if (bSimulating &&
		(Collision->GetPhysicsLinearVelocity().SizeSquared() > FMath::Square(8.0) ||
		 Collision->GetPhysicsAngularVelocityInDegrees().SizeSquared() > FMath::Square(15.0)))
	{
		return;
	}

	// A door placed directly at its rest pose (no launch) needs no floor check. After RestDeadline a character standing
	// in the door no longer blocks settling (character movement pushes it out); a door without a floor still waits.
	if ((bSimulating && !HasFloorBelow()) || (Now < RestDeadline && OverlapsCharacter()))
	{
		return;
	}

	Settle();
}

bool ATerDropPodDoor::HasFloorBelow() const
{
	FVector Center;
	FVector Extent;
	GetActorBounds(true, Center, Extent);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DropPodDoorRest), false, this);
	if (const ATerDropPod* Source = Pod.Get())
	{
		Query.AddIgnoredActor(Source);
	}

	FHitResult Floor;
	const FVector FloorEnd = Center - FVector::UpVector * (Extent.Z + 24.0);
	return GetWorld()->LineTraceSingleByChannel(Floor, Center, FloorEnd, ECC_WorldStatic, Query) && Floor.ImpactNormal.Z >= 0.5;
}

bool ATerDropPodDoor::OverlapsCharacter() const
{
	// Test the door's own rotated box: the axis-aligned bounds of a tilted door are far larger and kept it from settling
	// while a character merely stood nearby.
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DropPodDoorRest), false, this);
	FCollisionObjectQueryParams Characters;
	Characters.AddObjectTypesToQuery(ECC_Pawn);
	Characters.AddObjectTypesToQuery(TerObjectType::Player);
	Characters.AddObjectTypesToQuery(TerObjectType::Enemy);
	return GetWorld()->OverlapAnyTestByObjectType(Collision->GetComponentLocation(), Collision->GetComponentQuat(), Characters,
		FCollisionShape::MakeBox(Collision->GetScaledBoxExtent()), Query);
}

void ATerDropPodDoor::Settle()
{
	GetWorldTimerManager().ClearTimer(AttackTimer);
	GetWorldTimerManager().ClearTimer(RestTimer);
	Collision->SetSimulatePhysics(false);
	Collision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
	Collision->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Block);
	Collision->SetCollisionResponseToChannel(TerObjectType::Enemy, ECR_Block);
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Collision->SetCanEverAffectNavigation(true);
}
