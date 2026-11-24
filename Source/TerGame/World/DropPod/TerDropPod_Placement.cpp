#include "World/DropPod/TerDropPod.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Physics/TerPhysics.h"

namespace TerDropPod_PlacementPrivate
{
	bool IsBlockedByPlacement(const ACharacter& Character, const AActor& PlacedActor)
	{
		const UCapsuleComponent& Capsule = *Character.GetCapsuleComponent();
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(DropPodPlacementOverlap), false, &Character);
		const FCollisionResponseParams Responses(Capsule.GetCollisionResponseToChannels());
		TArray<FOverlapResult> Overlaps;
		Character.GetWorld()->OverlapMultiByChannel(Overlaps, Capsule.GetComponentLocation(),
			Capsule.GetComponentQuat(), Capsule.GetCollisionObjectType(), Capsule.GetCollisionShape(), Query, Responses);

		for (const FOverlapResult& Overlap : Overlaps)
		{
			if (Overlap.bBlockingHit && Overlap.GetActor() == &PlacedActor)
			{
				return true;
			}
		}

		return false;
	}

	bool FindSeparationLocation(const ACharacter& Character, const AActor& PlacedActor, FVector& OutLocation)
	{
		const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
		if (!Movement)
		{
			return false;
		}

		const UCapsuleComponent& Capsule = *Character.GetCapsuleComponent();
		const UWorld& World = *Character.GetWorld();
		const FVector Origin = Capsule.GetComponentLocation();
		FVector Outward = (Origin - PlacedActor.GetActorLocation()).GetSafeNormal2D();
		if (Outward.IsNearlyZero())
		{
			Outward = PlacedActor.GetActorForwardVector().GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
		}

		const FCollisionShape CapsuleShape = Capsule.GetCollisionShape();
		const FCollisionResponseParams Responses(Capsule.GetCollisionResponseToChannels());
		const FCollisionQueryParams DestinationQuery(SCENE_QUERY_STAT(DropPodSeparationDestination), false, &Character);
		FCollisionQueryParams PathQuery(SCENE_QUERY_STAT(DropPodSeparationPath), false, &Character);
		PathQuery.AddIgnoredActor(&PlacedActor);

		constexpr float SearchStep = 50.0f;
		constexpr int32 SearchRings = 8;
		constexpr float Angles[] = { 0.f, 45.f, -45.f, 90.f, -90.f, 135.f, -135.f, 180.f };
		constexpr float StepUp = 30.0f;
		constexpr float FloorSearchDistance = 90.0f;

		const bool bIsFalling = Movement->IsFalling();
		float CandidateFloorSearchDistance = FloorSearchDistance;
		if (bIsFalling)
		{
			CandidateFloorSearchDistance = FMath::Max(FloorSearchDistance, Capsule.GetScaledCapsuleHalfHeight() * 2.0f);
		}

		for (int32 Ring = 1; Ring <= SearchRings; ++Ring)
		{
			for (const float Angle : Angles)
			{
				const FVector Direction = Outward.RotateAngleAxis(Angle, FVector::UpVector);
				FVector Candidate = Origin + Direction * (Ring * SearchStep);
				if (!bIsFalling)
				{
					Candidate.Z += StepUp;
				}

				FFindFloorResult Floor;
				Movement->ComputeFloorDist(Candidate, CandidateFloorSearchDistance, CandidateFloorSearchDistance,
					Floor, Capsule.GetScaledCapsuleRadius());
				if (!Floor.IsWalkableFloor() || Floor.HitResult.GetActor() == &PlacedActor)
				{
					continue;
				}

				if (!bIsFalling)
				{
					Candidate.Z += 2.0f - Floor.GetDistanceToFloor();
				}

				if (World.OverlapBlockingTestByChannel(Candidate, Capsule.GetComponentQuat(),
					Capsule.GetCollisionObjectType(), CapsuleShape, DestinationQuery, Responses))
				{
					continue;
				}

				FHitResult PathHit;
				const FVector PathEnd(Candidate.X, Candidate.Y, FMath::Max(Origin.Z, Candidate.Z));
				if (World.SweepSingleByChannel(PathHit, Origin, PathEnd, Capsule.GetComponentQuat(),
					Capsule.GetCollisionObjectType(), CapsuleShape, PathQuery, Responses))
				{
					continue;
				}

				OutLocation = Character.GetActorLocation() + (Candidate - Origin);
				return true;
			}
		}

		return false;
	}
}

bool ATerDropPod::ResolvePlacementOverlaps(AActor& PlacedActor, uint64 Generation, bool bPlayerOnly)
{
	const EAppearancePhase ExpectedPhase = Phase;
	const TWeakObjectPtr<AActor> PlacedActorReference(&PlacedActor);
	FCollisionObjectQueryParams Objects(TerObjectType::Player);
	if (!bPlayerOnly)
	{
		Objects.AddObjectTypesToQuery(TerObjectType::Enemy);
	}

	const FCollisionQueryParams Query(SCENE_QUERY_STAT(DropPodPlacementCandidates), false, &PlacedActor);
	TInlineComponentArray<UPrimitiveComponent*> Components(&PlacedActor);
	TArray<FOverlapResult> Overlaps;
	TArray<TWeakObjectPtr<ACharacter>> Occupants;
	const bool bPlacedNonCharacterSummon = !bPlayerOnly && &PlacedActor != this && !PlacedActor.IsA<ACharacter>();
	TArray<FOverlapResult> ComponentOverlaps;

	for (const UPrimitiveComponent* Component : Components)
	{
		if (!IsValid(Component) || !Component->IsQueryCollisionEnabled() ||
			(Component->GetCollisionResponseToChannel(TerObjectType::Player) != ECR_Block &&
				(bPlayerOnly || Component->GetCollisionResponseToChannel(TerObjectType::Enemy) != ECR_Block)))
		{
			continue;
		}

		const FVector Extent = Component->Bounds.BoxExtent;
		if (Extent.IsNearlyZero())
		{
			continue;
		}

		GetWorld()->OverlapMultiByObjectType(Overlaps, Component->Bounds.Origin, FQuat::Identity,
			Objects, FCollisionShape::MakeBox(Extent), Query);
		for (const FOverlapResult& Overlap : Overlaps)
		{
			APawn* Pawn = Cast<APawn>(Overlap.GetActor());
			UPrimitiveComponent* OtherComponent = Overlap.GetComponent();
			if (!bPlayerOnly && IsValid(Pawn) && Pawn != this && !Pawn->IsA<ATerCharacter>() &&
				!Pawn->IsActorBeingDestroyed() && IsValid(OtherComponent))
			{
				const bool bNonCharacterSummon = !Pawn->IsA<ACharacter>() &&
					SpawnedSummons.Contains(TWeakObjectPtr<APawn>(Pawn));
				if ((bPlacedNonCharacterSummon || bNonCharacterSummon) &&
					Component->GetCollisionResponseToChannel(OtherComponent->GetCollisionObjectType()) == ECR_Block &&
					OtherComponent->GetCollisionResponseToChannel(Component->GetCollisionObjectType()) == ECR_Block)
				{
					const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
					if ((!ASC || !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)) &&
						OtherComponent->ComponentOverlapComponentWithResult(
							Component, Component->GetComponentLocation(), Component->GetComponentQuat(), Query, ComponentOverlaps))
					{
						FailAppearance(*FString::Printf(TEXT("No clear placement for %s overlapping %s."),
							*GetNameSafe(&PlacedActor), *GetNameSafe(Pawn)));
						return false;
					}
				}
			}

			ACharacter* Occupant = Cast<ACharacter>(Overlap.GetActor());
			if (IsValid(Occupant) && Overlap.GetComponent() == Occupant->GetCapsuleComponent() &&
				(!bPlayerOnly || Occupant->IsA<ATerCharacter>()))
			{
				Occupants.AddUnique(Occupant);
			}
		}
	}

	for (const TWeakObjectPtr<ACharacter>& OccupantReference : Occupants)
	{
		ACharacter* Occupant = OccupantReference.Get();
		if (!IsValid(Occupant) || Occupant->IsActorBeingDestroyed())
		{
			continue;
		}

		const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Occupant);
		if ((ASC && ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)) ||
			!TerDropPod_PlacementPrivate::IsBlockedByPlacement(*Occupant, PlacedActor))
		{
			continue;
		}

		const int32 OccupantSlot = SpawnedSummons.IndexOfByPredicate([Occupant](const TWeakObjectPtr<APawn>& Summon)
		{
			return Summon.Get() == Occupant;
		});
		if (OccupantSlot != INDEX_NONE)
		{
			const int32 PlacedSlot = SpawnedSummons.IndexOfByPredicate([&PlacedActor](const TWeakObjectPtr<APawn>& Summon)
			{
				return Summon.Get() == &PlacedActor;
			});
			if (PlacedSlot != INDEX_NONE)
			{
				FailAppearance(*FString::Printf(TEXT("No clear placement for summon slot %d (%s) overlapping summon slot %d (%s)."),
					PlacedSlot, *GetNameSafe(&PlacedActor), OccupantSlot, *GetNameSafe(Occupant)));
				return false;
			}
		}

		const UCharacterMovementComponent* Movement = Occupant->GetCharacterMovement();
		const bool bImmovableEnemy = !Occupant->IsA<ATerCharacter>() &&
			Movement && Movement->MovementMode == MOVE_None;
		FVector Location;
		if (OccupantSlot != INDEX_NONE || !Movement || bImmovableEnemy ||
			!TerDropPod_PlacementPrivate::FindSeparationLocation(*Occupant, PlacedActor, Location))
		{
			FailAppearance(*FString::Printf(TEXT("No clear placement for %s overlapping %s."),
				*GetNameSafe(Occupant), *GetNameSafe(&PlacedActor)));
			return false;
		}

		Occupant->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
		if (!IsCurrent(Generation) || Phase != ExpectedPhase || !PlacedActorReference.IsValid())
		{
			return false;
		}

		if (OccupantReference.IsValid() &&
			TerDropPod_PlacementPrivate::IsBlockedByPlacement(*Occupant, PlacedActor))
		{
			FailAppearance(*FString::Printf(TEXT("Placement could not separate %s from %s."),
				*GetNameSafe(Occupant), *GetNameSafe(&PlacedActor)));
			return false;
		}
	}

	return true;
}
