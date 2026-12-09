#include "World/Dropship/TerDropshipComponent.h"

#include "BrainComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Physics/TerPhysics.h"
#include "TerLogChannels.h"

void UTerDropshipComponent::InitializeCargoFloors()
{
	if (CargoRampCollisionTag.IsNone())
	{
		return;
	}

	AActor* Owner = GetOwner();
	const bool bNeedsSeparateFloorOwner = Owner->IsA<APawn>();
	const TArray<UActorComponent*> Components = Owner->GetComponentsByTag(UPrimitiveComponent::StaticClass(), CargoRampCollisionTag);
	for (UActorComponent* Component : Components)
	{
		UPrimitiveComponent* Floor = Cast<UPrimitiveComponent>(Component);
		if (!Floor || Floor == CargoSpawnVolume.Get() || Floor->GetFName() == CargoActivateZoneName)
		{
			continue;
		}
		if (!bNeedsSeparateFloorOwner)
		{
			CargoFloors.Add(Floor);
			continue;
		}

		UBoxComponent* SourceBox = Cast<UBoxComponent>(Floor);
		if (!SourceBox)
		{
			UE_LOG(LogTer, Warning, TEXT("Dropship %s: Pawn cargo floor %s must use a BoxComponent."), *GetPathName(), *GetNameSafe(Floor));
			continue;
		}
		if (!IsValid(CargoFloorOwner))
		{
			FActorSpawnParameters Params;
			Params.ObjectFlags |= RF_Transient;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			CargoFloorOwner = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), Owner->GetActorTransform(), Params);
			if (!IsValid(CargoFloorOwner))
			{
				return;
			}
		}

		UBoxComponent* CollisionBox = NewObject<UBoxComponent>(CargoFloorOwner, NAME_None, RF_Transient);
		if (!CargoFloorOwner->GetRootComponent())
		{
			CargoFloorOwner->SetRootComponent(CollisionBox);
		}
		CollisionBox->SetupAttachment(SourceBox);
		CollisionBox->SetBoxExtent(SourceBox->GetUnscaledBoxExtent());
		CollisionBox->SetCollisionObjectType(ECC_WorldDynamic);
		CollisionBox->SetCollisionResponseToChannels(SourceBox->GetCollisionResponseToChannels());
		CollisionBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CollisionBox->SetGenerateOverlapEvents(false);
		CollisionBox->SetCanEverAffectNavigation(false);
		CollisionBox->RegisterComponent();
		SourceBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (Floor == CargoBaseFloor.Get())
		{
			CargoBaseFloor = CollisionBox;
		}
		CargoFloors.Add(CollisionBox);
	}
}

void UTerDropshipComponent::SpawnCargoBatch()
{
	const ETerDropshipState BatchState = State;
	const int32 BatchSize = PendingCargo.Num();
	for (int32 Index = 0; Index < BatchSize && State == BatchState && !PendingCargo.IsEmpty(); ++Index)
	{
		SpawnNextCargo();
	}
}

void UTerDropshipComponent::SpawnNextCargo()
{
	const TSoftClassPtr<APawn> SoftClass = PendingCargo[0];
	PendingCargo.RemoveAt(0);
	UClass* EnemyClass = SoftClass.Get();
	if (!EnemyClass)
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: cargo class %s is missing."), *GetPathName(), *SoftClass.ToString());
		return;
	}
	const ETerDropshipState BatchState = State;
	const bool bRefilling = BatchState == ETerDropshipState::Dropping;

	const FTransform MeshTransform = Mesh->GetComponentTransform();
	const FVector Nose = MeshTransform.TransformVectorNoScale(FVector::YAxisVector);
	const FRotator Rotation(0.0, Nose.Rotation().Yaw, 0.0);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
	APawn* Enemy = nullptr;
	const ACharacter* CharacterDefault = Cast<ACharacter>(EnemyClass->GetDefaultObject());
	const UBoxComponent* SpawnBox = Cast<UBoxComponent>(CargoSpawnVolume.Get());
	const UBoxComponent* PlacementBox = SpawnBox ? SpawnBox : Cast<UBoxComponent>(CargoBaseFloor.Get());
	if (PlacementBox && CharacterDefault)
	{
		UPrimitiveComponent* Base = CargoBaseFloor.Get();
		if (SpawnBox)
		{
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		}
		const UCapsuleComponent* Capsule = CharacterDefault->GetCapsuleComponent();
		const float Radius = Capsule->GetScaledCapsuleRadius();
		const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		const float SpawnClearance = FMath::Max(0.0f, CargoSpawnClearance);
		const float ClearanceRadius = Radius + SpawnClearance;
		const FVector Extent = PlacementBox->GetScaledBoxExtent();
		const FTransform BoxTransform(PlacementBox->GetComponentQuat(), PlacementBox->GetComponentLocation());
		const FVector CapsuleExtent(Radius, Radius, HalfHeight);
		const double Step = FMath::Max(2.0 * Radius + SpawnClearance, static_cast<double>(UCharacterMovementComponent::MIN_FLOOR_DIST));
		const int32 SideColumns = FMath::FloorToInt((Extent.X - CapsuleExtent.X) / Step);
		const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight);
		const FCollisionShape EnemyClearanceShape = FCollisionShape::MakeCapsule(ClearanceRadius, HalfHeight + SpawnClearance);
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(DropshipCargoPlacement), false);
		const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
		FCollisionObjectQueryParams Occupants;
		Occupants.AddObjectTypesToQuery(TerObjectType::Enemy);
		if (!SpawnBox)
		{
			Occupants.AddObjectTypesToQuery(ECC_Pawn);
		}
		const double RowDirection = bRefilling ? 1.0 : -1.0;
		const double YLimit = Extent.Y - CapsuleExtent.Y;
		TArray<FOverlapResult> EnemyOverlaps;
		for (double Y = -RowDirection * YLimit; FMath::Abs(Y) <= YLimit + UE_KINDA_SMALL_NUMBER && !IsValid(Enemy)
			&& State == BatchState; Y += RowDirection * Step)
		{
			for (int32 Column = -SideColumns; Column <= SideColumns; ++Column)
			{
				const FVector Top = BoxTransform.TransformPosition(FVector(Column * Step, Y, Extent.Z));
				const FVector Bottom = BoxTransform.TransformPosition(FVector(Column * Step, Y, -Extent.Z));
				const FVector Clearance = FVector::UpVector * (HalfHeight + UCharacterMovementComponent::MAX_FLOOR_DIST);
				FHitResult FloorHit;
				const bool bHitFloor = Base && Base->LineTraceComponent(FloorHit, Top + Clearance, Bottom - Clearance, Query);
				if (!SpawnBox && !bHitFloor)
				{
					continue;
				}
				const FVector Candidate = (bHitFloor ? FloorHit.ImpactPoint : Bottom) + Clearance;
				if (SpawnBox)
				{
					const FVector Local = BoxTransform.InverseTransformPosition(Candidate).GetAbs();
					if (Local.X > Extent.X - CapsuleExtent.X + UE_KINDA_SMALL_NUMBER
						|| Local.Y > Extent.Y - CapsuleExtent.Y + UE_KINDA_SMALL_NUMBER
						|| Local.Z > Extent.Z)
					{
						continue;
					}
				}
				const bool bOverlapsStagedCargo = SpawnBox && WalkingCargo.ContainsByPredicate([&Candidate, ClearanceRadius, HalfHeight](const FCargoWalk& Walk)
				{
					const ACharacter* Other = Walk.Character.Get();
					if (!Other)
					{
						return false;
					}
					const UCapsuleComponent* OtherCapsule = Other->GetCapsuleComponent();
					const FVector Offset = Candidate - OtherCapsule->GetComponentLocation();
					return Offset.SizeSquared2D() < FMath::Square(ClearanceRadius + OtherCapsule->GetScaledCapsuleRadius())
						&& FMath::Abs(Offset.Z) < HalfHeight + OtherCapsule->GetScaledCapsuleHalfHeight();
				});
				if (bOverlapsStagedCargo)
				{
					continue;
				}
				EnemyOverlaps.Reset();
				GetWorld()->OverlapMultiByObjectType(EnemyOverlaps, Candidate, FQuat::Identity, Occupants, EnemyClearanceShape, Query);
				bool bOverlapsEnemyCapsule = false;
				for (const FOverlapResult& Overlap : EnemyOverlaps)
				{
					const ACharacter* Other = Cast<ACharacter>(Overlap.GetActor());
					if (!SpawnBox || !Other || Overlap.GetComponent() == Other->GetCapsuleComponent())
					{
						bOverlapsEnemyCapsule = true;
						break;
					}
				}
				if (!bOverlapsEnemyCapsule
					&& (SpawnBox || !GetWorld()->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, Capsule->GetCollisionObjectType(), Shape, Query, Responses)))
				{
					Enemy = GetWorld()->SpawnActor<APawn>(EnemyClass, Candidate, Rotation, Params);
					if (IsValid(Enemy) || State != BatchState)
					{
						break;
					}
				}
			}
		}
		if (!IsValid(Enemy))
		{
			if (State == BatchState)
			{
				PendingCargo.Add(SoftClass);
				UE_LOG(LogTer, Verbose, TEXT("Dropship %s: cargo %s is waiting for a clear slot on %s."),
					*GetPathName(), *GetNameSafe(EnemyClass), *GetNameSafe(PlacementBox));
			}
			return;
		}
	}
	else
	{
		UE_LOG(LogTer, Warning, TEXT("Dropship %s: cargo %s requires a placement box and a character capsule."),
			*GetPathName(), *GetNameSafe(EnemyClass));
	}
	if (!IsValid(Enemy))
	{
		return;
	}
	if (!Enemy->GetController())
	{
		Enemy->SpawnDefaultController();
	}
	SpawnedCargo.RemoveAll([](const TWeakObjectPtr<APawn>& Entry) { return !Entry.IsValid(); });
	SpawnedCargo.Add(Enemy);
	const int32 Index = DropIndex++;
	if (ACharacter* Character = Cast<ACharacter>(Enemy); Character && CargoWalkDistance > 0.0f && State == BatchState)
	{
		UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
		FCargoWalk& Walk = WalkingCargo.AddDefaulted_GetRef();
		if (AController* Controller = Character->GetController())
		{
			if (UBrainComponent* Brain = Controller->FindComponentByClass<UBrainComponent>(); Brain && Brain->IsRunning() && !Brain->IsPaused())
			{
				Brain->PauseLogic(TEXT("Dropship cargo walk"));
				Walk.PausedBrain = Brain;
			}
			Controller->StopMovement();
		}
		Walk.Character = Character;
		Walk.StartOffset = MeshTransform.InverseTransformPosition(Character->GetActorLocation());
		if (!CargoExitSockets.IsEmpty())
		{
			const FName Socket = CargoExitSockets[Index % CargoExitSockets.Num()];
			if (Mesh->DoesSocketExist(Socket))
			{
				Walk.ExitSocket = Socket;
			}
		}
		Walk.bPreviousRunPhysicsWithoutController = Movement->bRunPhysicsWithNoController;
		Movement->bRunPhysicsWithNoController = true;

		Movement->StopMovementImmediately();
		Movement->bForceNextFloorCheck = true;
		Movement->SetMovementMode(MOVE_Walking);
		FFindFloorResult CargoFloor;
		Movement->FindFloor(Character->GetActorLocation(), CargoFloor, false);
		if (!CargoFloor.IsWalkableFloor())
		{
			UE_LOG(LogTer, Warning, TEXT("Dropship %s: cargo %s has no walkable floor at %s."),
				*GetPathName(), *GetNameSafe(Character), *Character->GetActorLocation().ToString());
		}
		return;
	}
	DroppedEnemies.Add(Enemy);
}

TArray<APawn*> UTerDropshipComponent::GetSpawnedCargoEnemies() const
{
	TArray<APawn*> Enemies;
	Enemies.Reserve(WalkingCargo.Num());
	for (const FCargoWalk& Walk : WalkingCargo)
	{
		if (ACharacter* Character = Walk.Character.Get())
		{
			Enemies.AddUnique(Character);
		}
	}
	return Enemies;
}

void UTerDropshipComponent::UpdateCargoWalks(float DeltaTime)
{
	const FTransform MeshTransform = Mesh->GetComponentTransform();
	const UBoxComponent* Ramp = nullptr;
	for (const TWeakObjectPtr<UPrimitiveComponent>& Floor : CargoFloors)
	{
		if (Floor.Get() != CargoBaseFloor.Get() && (Ramp = Cast<UBoxComponent>(Floor.Get())))
		{
			break;
		}
	}
	for (int32 Index = 0; Index < WalkingCargo.Num();)
	{
		FCargoWalk& Walk = WalkingCargo[Index];
		ACharacter* Character = Walk.Character.Get();
		if (!Character)
		{
			WalkingCargo.RemoveAt(Index, EAllowShrinking::No);
			continue;
		}

		UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
		if (!CargoActivateZoneExtent.IsNearlyZero())
		{
			if (!UpdateCargoZoneAlignment(Walk, *Character))
			{
				if (Walk.bEnteredActivateZone || Walk.bReleasedToFall)
				{
					++Index;
					continue;
				}
			}
			else
			{
				const TWeakObjectPtr<UBrainComponent> PausedBrain = Walk.PausedBrain;
				Movement->bRunPhysicsWithNoController = Walk.bPreviousRunPhysicsWithoutController;
				WalkingCargo.RemoveAt(Index, EAllowShrinking::No);
				Movement->StopMovementImmediately();
				if (UBrainComponent* Brain = PausedBrain.Get(); Brain && Brain->IsPaused())
				{
					Brain->ResumeLogic(TEXT("Dropship cargo aligned"));
				}
				continue;
			}
		}
		Walk.bWasGrounded |= Movement->IsMovingOnGround();
		const bool bHasSocket = !Walk.ExitSocket.IsNone();
		if (bHasSocket && Walk.MoveDeadline <= 0.0f)
		{
			float& NextStart = NextCargoStartBySocket.FindOrAdd(Walk.ExitSocket);
			if (DropTimer < NextStart)
			{
				++Index;
				continue;
			}
			NextStart = DropTimer + FMath::Max(0.0f, CargoSocketStartInterval);
			const float* OverrideTimeout = CargoSocketWalkTimeoutOverrides.Find(Walk.ExitSocket);
			Walk.MoveDeadline = DropTimer + FMath::Max(0.1f, OverrideTimeout ? *OverrideTimeout : CargoSocketWalkTimeout);
		}
		const bool bSocketTimedOut = bHasSocket && DropTimer >= Walk.MoveDeadline;
		const FVector WorldStart = MeshTransform.TransformPosition(Walk.StartOffset);
		const FVector WorldEdge = bHasSocket ? Mesh->GetSocketLocation(Walk.ExitSocket)
			: MeshTransform.TransformPosition(Walk.StartOffset + FVector::YAxisVector * CargoWalkDistance);
		const FVector CharacterLocation = Character->GetActorLocation();
		const FVector ToEdge = WorldEdge - CharacterLocation;
		const FVector Forward = (WorldEdge - WorldStart).GetSafeNormal2D();
		const double Radius = Character->GetCapsuleComponent()->GetScaledCapsuleRadius();
		const double ReachDistance = FMath::Max(Radius, Movement->Velocity.Size2D() * DeltaTime);
		FVector MoveTarget = WorldEdge;
		if (bHasSocket && Ramp && !Walk.bReachedRamp)
		{
			const FTransform RampTransform(Ramp->GetComponentQuat(), Ramp->GetComponentLocation());
			const FVector Extent = Ramp->GetScaledBoxExtent();
			const double EntryY = -Extent.Y + FMath::Min(Radius, Extent.Y);
			Walk.bReachedRamp = RampTransform.InverseTransformPosition(CharacterLocation).Y >= EntryY;
			if (!Walk.bReachedRamp)
			{
				const double LaneLimit = FMath::Max(0.0, Extent.X - Radius);
				const double LaneX = FMath::Clamp(RampTransform.InverseTransformPosition(WorldEdge).X, -LaneLimit, LaneLimit);
				MoveTarget = RampTransform.TransformPosition(FVector(LaneX, EntryY + FMath::Min(Radius, Extent.Y), Extent.Z));
			}
		}
		const bool bAtEdge = bHasSocket
			? (!Ramp || Walk.bReachedRamp) && ToEdge.SizeSquared2D() <= FMath::Square(ReachDistance)
			: CargoFloors.IsEmpty() && FVector::DotProduct(ToEdge, Forward) <= 0.0;
		const bool bFellWithoutSocket = !bHasSocket && Walk.bWasGrounded && Movement->IsFalling();
		if (!bAtEdge && !bFellWithoutSocket && !bSocketTimedOut)
		{
			Character->AddMovementInput(bHasSocket ? (MoveTarget - CharacterLocation).GetSafeNormal2D() : Forward, 1.0f, true);
			++Index;
			continue;
		}

		const TWeakObjectPtr<UBrainComponent> PausedBrain = Walk.PausedBrain;
		const bool bWaitForZone = !CargoActivateZoneExtent.IsNearlyZero();
		if (bWaitForZone)
		{
			Walk.bReleasedToFall = true;
			++Index;
		}
		else
		{
			Movement->bRunPhysicsWithNoController = Walk.bPreviousRunPhysicsWithoutController;
			WalkingCargo.RemoveAt(Index, EAllowShrinking::No);
			DroppedEnemies.Add(Character);
		}
		if (bAtEdge || bSocketTimedOut)
		{
			for (const TWeakObjectPtr<UPrimitiveComponent>& Floor : CargoFloors)
			{
				if (UPrimitiveComponent* Component = Floor.Get())
				{
					Character->GetCapsuleComponent()->IgnoreComponentWhenMoving(Component, true);
				}
			}
			Movement->SetMovementMode(MOVE_Falling);
		}
		if (UBrainComponent* Brain = PausedBrain.Get(); !bWaitForZone && Brain && Brain->IsPaused())
		{
			Brain->ResumeLogic(TEXT("Dropship cargo walk"));
		}
		if (State != ETerDropshipState::Dropping)
		{
			return;
		}
	}
}

bool UTerDropshipComponent::UpdateCargoZoneAlignment(FCargoWalk& Walk, ACharacter& Character)
{
	UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
	UCapsuleComponent* Capsule = Character.GetCapsuleComponent();
	const double Radius = Capsule->GetScaledCapsuleRadius();
	const FVector Local = CargoActivateZoneTransform.InverseTransformPosition(Character.GetActorLocation());
	if (!Walk.bEnteredActivateZone)
	{
		const FVector Outside = (Local.GetAbs() - CargoActivateZoneExtent).ComponentMax(FVector::ZeroVector);
		const FVector CapsuleAxis = CargoActivateZoneTransform.InverseTransformVectorNoScale(FVector::UpVector).GetAbs();
		const FVector CapsuleExtent = FVector(Radius) + CapsuleAxis * (Capsule->GetScaledCapsuleHalfHeight() - Radius);
		if (Outside.X > CapsuleExtent.X || Outside.Y > CapsuleExtent.Y || Outside.Z > CapsuleExtent.Z)
		{
			return false;
		}
		Walk.bEnteredActivateZone = true;
		DroppedEnemies.AddUnique(&Character);
		Character.ConsumeMovementInputVector();
		Capsule->IgnoreActorWhenMoving(GetOwner(), true);
		if (IsValid(CargoFloorOwner))
		{
			Capsule->IgnoreActorWhenMoving(CargoFloorOwner, true);
		}
	}

	const UPrimitiveComponent* MovementBase = Character.GetMovementBase();
	if (MovementBase && (MovementBase->GetOwner() == GetOwner() || MovementBase->GetOwner() == CargoFloorOwner))
	{
		Movement->SetMovementMode(MOVE_Falling);
		return false;
	}
	if (!MovementBase || !Movement->IsMovingOnGround())
	{
		return false;
	}

	if (!Walk.ZoneSlot.IsSet())
	{
		const double Clearance = FMath::Max(0.0f, CargoAlignmentClearance);
		const double Step = FMath::Max(1.0, 2.0 * Radius + Clearance);
		const double XLimit = CargoActivateZoneExtent.X - Radius;
		const double YLimit = CargoActivateZoneExtent.Y - Radius;
		const double FootZ = Character.GetActorLocation().Z - Capsule->GetScaledCapsuleHalfHeight();
		const double TraceDepth = FMath::Max(CargoActivateZoneExtent.Size(), static_cast<double>(Movement->MaxStepHeight));
		FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(DropshipCargoAlignmentGround), false, GetOwner());
		GroundQuery.AddIgnoredActor(&Character);
		if (IsValid(CargoFloorOwner))
		{
			GroundQuery.AddIgnoredActor(CargoFloorOwner);
		}
		FCollisionResponseParams GroundResponses(Capsule->GetCollisionResponseToChannels());
		GroundResponses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		GroundResponses.CollisionResponse.SetResponse(TerObjectType::Enemy, ECR_Ignore);
		GroundResponses.CollisionResponse.SetResponse(TerObjectType::Player, ECR_Ignore);
		for (double Y = -YLimit; Y <= YLimit && !Walk.ZoneSlot.IsSet(); Y += Step)
		{
			for (double X = -XLimit; X <= XLimit; X += Step)
			{
				const FVector Candidate(X, Y, 0.0);
				bool bOccupied = false;
				for (const APawn* DroppedPawn : DroppedEnemies)
				{
					const ACharacter* Other = Cast<ACharacter>(DroppedPawn);
					if (!IsValid(Other) || Other == &Character)
					{
						continue;
					}
					const FCargoWalk* OtherWalk = WalkingCargo.FindByPredicate([Other](const FCargoWalk& Entry)
					{
						return Entry.Character.Get() == Other;
					});
					const FVector OtherLocation = OtherWalk && OtherWalk->ZoneSlot.IsSet() ? OtherWalk->ZoneSlot.GetValue()
						: CargoActivateZoneTransform.InverseTransformPosition(Other->GetActorLocation());
					const double RequiredGap = Radius + Other->GetCapsuleComponent()->GetScaledCapsuleRadius() + Clearance;
					if (FVector::DistSquared2D(Candidate, OtherLocation) < FMath::Square(RequiredGap))
					{
						bOccupied = true;
						break;
					}
				}
				if (!bOccupied)
				{
					const FVector WorldSlot = CargoActivateZoneTransform.TransformPosition(Candidate);
					const FVector TraceStart(WorldSlot.X, WorldSlot.Y, FootZ + Movement->MaxStepHeight);
					const FVector TraceEnd(WorldSlot.X, WorldSlot.Y, FootZ - TraceDepth);
					FHitResult GroundHit;
					if (GetWorld()->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, Capsule->GetCollisionObjectType(), GroundQuery, GroundResponses)
						&& Movement->IsWalkable(GroundHit))
					{
						Walk.ZoneSlot = Candidate;
						Walk.ZoneGroundHeight = GroundHit.ImpactPoint.Z;
						break;
					}
				}
			}
		}
	}

	if (!Walk.ZoneSlot.IsSet())
	{
		return false;
	}
	const FVector Target = CargoActivateZoneTransform.TransformPosition(Walk.ZoneSlot.GetValue());
	const FVector ToTarget = Target - Character.GetActorLocation();
	const double FootZ = Character.GetActorLocation().Z - Capsule->GetScaledCapsuleHalfHeight();
	if (ToTarget.SizeSquared2D() <= FMath::Square(Radius * 0.5)
		&& FMath::Abs(FootZ - Walk.ZoneGroundHeight) <= Movement->MaxStepHeight + UCharacterMovementComponent::MAX_FLOOR_DIST)
	{
		return true;
	}
	Character.AddMovementInput(ToTarget.GetSafeNormal2D(), 1.0f, true);
	return false;
}

void UTerDropshipComponent::SetCargoFloorCollision(bool bEnabled)
{
	const ECollisionEnabled::Type Mode = bEnabled ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision;
	for (const TWeakObjectPtr<UPrimitiveComponent>& Floor : CargoFloors)
	{
		if (UPrimitiveComponent* Component = Floor.Get())
		{
			Component->SetCollisionEnabled(Mode);
		}
	}
}

void UTerDropshipComponent::ReleaseWalkingCargo()
{
	SetCargoFloorCollision(false);
	NextCargoStartBySocket.Reset();
	const UWorld* World = GetWorld();
	const TArray<FCargoWalk> ReleasedCargo = MoveTemp(WalkingCargo);
	for (const FCargoWalk& Walk : ReleasedCargo)
	{
		if (ACharacter* Character = Walk.Character.Get())
		{
			Character->GetCharacterMovement()->bRunPhysicsWithNoController = Walk.bPreviousRunPhysicsWithoutController;
		}
		if (UBrainComponent* Brain = Walk.PausedBrain.Get(); World && !World->bIsTearingDown && Brain && Brain->IsPaused())
		{
			Brain->ResumeLogic(TEXT("Dropship cargo walk"));
		}
	}
}
