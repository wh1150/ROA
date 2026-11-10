#include "Interaction/Action/TerInteractionAction_Rest.h"

#include "Character/TerCharacter.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Interaction/TerInteractable.h"
#include "Interaction/TerInteractableActor.h"
#include "Player/Abilities/TerGameplayAbility_Rest.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"
#include "World/Progress/TerWorldProgressComponent.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInteractionAction_Rest)

#define LOCTEXT_NAMESPACE "TerInteractionAction_Rest"

UTerInteractionAction_Rest::UTerInteractionAction_Rest()
{
	Verb = LOCTEXT("RestVerb", "휴식");
}

bool UTerInteractionAction_Rest::CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const
{
	const UTerPlayerAbilitySystemComponent* ASC = IsValid(Interactor) ? Interactor->GetTerAbilitySystemComponent() : nullptr;
	const UTerWorldProgressComponent* Progress = IsValid(Target) ? Target->FindComponentByClass<UTerWorldProgressComponent>() : nullptr;
	return ASC && Interactor->HasAuthority() && ASC->GetAvatarActor() == Interactor
		&& !ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Rest)
		&& !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)
		&& Progress && Progress->IsProgressReady() && Progress->IsPersistentParticipant();
}

void UTerInteractionAction_Rest::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	if (!CanExecute(Interactor, Target))
	{
		return;
	}

	if (!UTerGameplayAbility_Rest::Start(Interactor, Target, this, ETerRestStartMode::Interaction))
	{
		UE_LOG(LogTer, Warning, TEXT("Rest interaction '%s' could not start its rest ability."), *GetNameSafe(Target));
	}
}

bool UTerInteractionAction_Rest::StartSeated(ATerCharacter* Interactor, AActor* Target, bool bPerformRestProcessing, bool bDeferExitInput)
{
	const ETerRestStartMode Mode = bDeferExitInput
		? (bPerformRestProcessing ? ETerRestStartMode::SeatedWithRestProcessingHeld : ETerRestStartMode::SeatedPresentationHeld)
		: (bPerformRestProcessing ? ETerRestStartMode::SeatedWithRestProcessing : ETerRestStartMode::SeatedPresentationOnly);
	return UTerGameplayAbility_Rest::Start(Interactor, Target, this, Mode);
}

bool UTerInteractionAction_Rest::StartSeatedAtRestPoint(ATerCharacter* Interactor, AActor* Target, bool bPerformRestProcessing, bool bDeferExitInput)
{
	UTerInteractionAction_Rest* Action = FindRestAction(Interactor, Target);
	return Action && Action->StartSeated(Interactor, Target, bPerformRestProcessing, bDeferExitInput);
}

UTerInteractionAction_Rest* UTerInteractionAction_Rest::FindRestAction(ATerCharacter* Interactor, AActor* Target, bool bRequireExecutable)
{
	if (!IsValid(Target) || !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass()))
	{
		return nullptr;
	}
	if (!bRequireExecutable)
	{
		if (const ATerInteractableActor* Actor = Cast<ATerInteractableActor>(Target))
		{
			for (UTerInteractionAction* ConfiguredAction : Actor->GetConfiguredInteractionActions())
			{
				if (UTerInteractionAction_Rest* Rest = Cast<UTerInteractionAction_Rest>(ConfiguredAction))
				{
					return Rest;
				}
			}
			return nullptr;
		}
	}
	TArray<FTerInteractionOption> Options;
	ITerInteractable::Execute_GetInteractionOptions(Target, Interactor, Options);
	for (const FTerInteractionOption& Option : Options)
	{
		if (UTerInteractionAction_Rest* Action = Cast<UTerInteractionAction_Rest>(Option.Action); Action && Option.Target == Target)
		{
			return Action;
		}
	}
	return nullptr;
}

FTransform UTerInteractionAction_Rest::GetGroundSeatTransform(const ATerCharacter* Interactor, const AActor* Target) const
{
	FVector Outward = (Interactor->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
	if (Outward.IsNearlyZero())
	{
		Outward = Target->GetActorForwardVector().GetSafeNormal2D();
	}
	if (Outward.IsNearlyZero())
	{
		Outward = FVector::ForwardVector;
	}
	const FVector Location = Target->GetActorLocation() + Outward * CenterSeatRadius
		+ FVector(0.0, 0.0, Interactor->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + CenterSeatHeightOffset);
	return FTransform((-Outward).Rotation(), Location);
}

void UTerInteractionAction_Rest::GetRestCollisionActors(AActor* Target, TArray<AActor*>& OutActors)
{
	OutActors.Reset();
	if (!IsValid(Target))
	{
		return;
	}

	OutActors.Add(Target);
	TArray<AActor*> Attached;
	Target->GetAttachedActors(Attached, false, true);
	TArray<AActor*> Children;
	Target->GetAllChildActors(Children, true);
	Attached.Append(Children);
	for (AActor* Actor : Attached)
	{
		if (IsValid(Actor))
		{
			OutActors.AddUnique(Actor);
		}
	}
}

bool UTerInteractionAction_Rest::IsStandingPlacementClear(const ATerCharacter* Interactor, const FTransform& Transform,
	FString* OutFailureReason, AActor* IgnoredRestPoint)
{
	if (OutFailureReason)
	{
		OutFailureReason->Reset();
	}
	if (!IsValid(Interactor) || Transform.ContainsNaN())
	{
		if (OutFailureReason)
		{
			*OutFailureReason = TEXT("[InvalidStandingInput] invalid character or nonfinite transform");
		}
		return false;
	}

	const UCapsuleComponent* Capsule = Interactor->GetCapsuleComponent();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerRestStandingPlacement), false, Interactor);
	TArray<AActor*> Attached;
	Interactor->GetAttachedActors(Attached, false, true);
	Params.AddIgnoredActors(Attached);
	if (IsValid(IgnoredRestPoint))
	{
		TArray<AActor*> Furniture;
		GetRestCollisionActors(IgnoredRestPoint, Furniture);
		Params.AddIgnoredActors(Furniture);
	}
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		FMath::Max(1.0f, Capsule->GetScaledCapsuleRadius() - 2.0f),
		FMath::Max(1.0f, Capsule->GetScaledCapsuleHalfHeight() - 2.0f));
	UWorld* World = Interactor->GetWorld();
	if (World->OverlapBlockingTestByChannel(Transform.GetLocation(), Transform.GetRotation(),
		Capsule->GetCollisionObjectType(), Shape, Params, Responses))
	{
		if (OutFailureReason)
		{
			*OutFailureReason = TEXT("[StandingOverlap] standing capsule overlaps a blocker");
			TArray<FOverlapResult> Overlaps;
			World->OverlapMultiByChannel(Overlaps, Transform.GetLocation(), Transform.GetRotation(),
				Capsule->GetCollisionObjectType(), Shape, Params, Responses);
			for (const FOverlapResult& Overlap : Overlaps)
			{
				if (!Overlap.bBlockingHit)
				{
					continue;
				}
				const UPrimitiveComponent* Blocker = Overlap.GetComponent();
				*OutFailureReason += FString::Printf(TEXT("; Actor=%s Component=%s Profile=%s ObjectChannel=%d"),
					*GetPathNameSafe(Overlap.GetActor()), *GetNameSafe(Blocker),
					Blocker ? *Blocker->GetCollisionProfileName().ToString() : TEXT("None"),
					Blocker ? int32(Blocker->GetCollisionObjectType()) : INDEX_NONE);
			}
		}
		return false;
	}

	FHitResult Floor;
	const bool bHitFloor = World->SweepSingleByChannel(Floor, Transform.GetLocation(),
		Transform.GetLocation() - FVector(0.0f, 0.0f, 30.0f), Transform.GetRotation(),
		Capsule->GetCollisionObjectType(), Shape, Params, Responses);
	if (!bHitFloor)
	{
		if (OutFailureReason)
		{
			*OutFailureReason = FString::Printf(TEXT("[FloorMissing] capsule sweep Start=%s End=%s: no blocking floor within 30cm"),
				*Transform.GetLocation().ToString(), *(Transform.GetLocation() - FVector(0.0f, 0.0f, 30.0f)).ToString());
		}
		return false;
	}
	if (!Interactor->GetCharacterMovement()->IsWalkable(Floor))
	{
		if (OutFailureReason)
		{
			*OutFailureReason = FString::Printf(TEXT("[FloorNotWalkable] Actor=%s Component=%s Impact=%s Normal=%s RequiredNormalZ=%.3f StartPenetrating=%d PenetrationDepth=%.3f Distance=%.3f"),
				*GetPathNameSafe(Floor.GetActor()), *GetNameSafe(Floor.GetComponent()), *Floor.ImpactPoint.ToString(),
				*Floor.ImpactNormal.ToString(), Interactor->GetCharacterMovement()->GetWalkableFloorZ(),
				int32(Floor.bStartPenetrating), Floor.PenetrationDepth, Floor.Distance);
		}
		return false;
	}
	return true;
}

bool UTerInteractionAction_Rest::ResolvePlacement(const ATerCharacter* Interactor, AActor* Target,
	bool bDefaultSide, FTerRestPlacement& OutPlacement) const
{
	if (!IsValid(Interactor) || !IsValid(Target))
	{
		return false;
	}

	const bool bAuthoredSeats = SeatMode == ETerRestSeatMode::Chair;
	if (bAuthoredSeats && ChairSeats.IsEmpty())
	{
		UE_LOG(LogTer, Warning, TEXT("Rest '%s': [NoChairSeats] Chair mode requires at least one ChairSeats entry. Configure approach and seat ground transforms."),
			*GetNameSafe(Target));
		return false;
	}
	const int32 CandidateCount = bAuthoredSeats ? ChairSeats.Num() : 1;
	const float HalfHeight = Interactor->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector CapsuleOffset(0.0f, 0.0f, HalfHeight);
	float BestDistance = TNumericLimits<float>::Max();
	bool bFound = false;
	for (int32 Index = 0; Index < CandidateCount; ++Index)
	{
		FTerRestPlacement Candidate;
		if (bAuthoredSeats)
		{
			const FTransform FloorSeat = ChairSeats[Index].SeatTransform * Target->GetActorTransform();
			const FTransform FloorApproach = ChairSeats[Index].ApproachTransform * Target->GetActorTransform();
			Candidate.Seat = FTransform(FRotator(0.0f, FloorSeat.Rotator().Yaw, 0.0f),
				FloorSeat.GetLocation() + CapsuleOffset);
			Candidate.Approach = FTransform(FRotator(0.0f, FloorApproach.Rotator().Yaw, 0.0f),
				FloorApproach.GetLocation() + CapsuleOffset);
		}
		else
		{
			Candidate.Seat = GetGroundSeatTransform(Interactor, Target);
			Candidate.Approach = Candidate.Seat;
			// Ground rest keeps its existing standing capsule point.
			Candidate.Approach.AddToTranslation(FVector(0.0f, 0.0f, -CenterSeatHeightOffset));
		}

		FString FailureReason;
		bool bCandidateValid = false;
		const float PairDistance = FVector::Dist(Candidate.Approach.GetLocation(), Candidate.Seat.GetLocation());
		if (Candidate.Approach.ContainsNaN() || Candidate.Seat.ContainsNaN())
		{
			FailureReason = TEXT("[InvalidTransform] approach or seat contains nonfinite values");
		}
		else if (PairDistance > MaxSeatTransitionDistance)
		{
			FailureReason = TEXT("[TransitionDistance] approach-to-seat distance exceeds MaxSeatTransitionDistance");
		}
		else
		{
			bCandidateValid = IsStandingPlacementClear(Interactor, Candidate.Approach, &FailureReason, Target);
			if (bCandidateValid)
			{
				bCandidateValid = IsTransitionPathClear(Interactor, Target, Candidate.Approach, Candidate.Seat, &FailureReason);
			}
		}
		if (!bCandidateValid)
		{
			const UCapsuleComponent* Capsule = Interactor->GetCapsuleComponent();
			UE_LOG(LogTer, Warning, TEXT("Rest '%s' candidate[%d] rejected: %s\n  ApproachFloorWorld=%s CapsuleWorld=%s SeatFloorWorld=%s SeatCapsuleWorld=%s\n  CapsuleRadius=%.2f HalfHeight=%.2f QueryChannel=%d SelfIgnored=%s\n  RestActorWorld=%s RestActorScale=%s PairDistance=%.2f MaxSeatTransitionDistance=%.2f"),
				*GetNameSafe(Target), Index, *FailureReason,
				*(Candidate.Approach.GetLocation() - CapsuleOffset).ToString(),
				*Candidate.Approach.GetLocation().ToString(), *(Candidate.Seat.GetLocation() - CapsuleOffset).ToString(),
				*Candidate.Seat.GetLocation().ToString(),
				Capsule->GetScaledCapsuleRadius(), HalfHeight, int32(Capsule->GetCollisionObjectType()),
				*GetPathNameSafe(Interactor), *Target->GetActorLocation().ToString(),
				*Target->GetActorScale3D().ToString(), PairDistance, MaxSeatTransitionDistance);
			continue;
		}

		const float Distance = FVector::DistSquared2D(Interactor->GetActorLocation(), Candidate.Approach.GetLocation());
		if (!bFound || Distance < BestDistance)
		{
			BestDistance = Distance;
			OutPlacement = Candidate;
			bFound = true;
		}
		if (bDefaultSide)
		{
			break;
		}
	}
	return bFound;
}

bool UTerInteractionAction_Rest::CanStartSeatTransition(const ATerCharacter* Interactor, AActor* Target,
	const FTerRestPlacement& Placement) const
{
	if (!IsValid(Interactor) || !IsValid(Target) || Placement.Seat.ContainsNaN()
		|| FVector::Dist2D(Interactor->GetActorLocation(), Placement.Approach.GetLocation()) > ApproachAcceptanceRadius + 2.0f
		|| FMath::Abs(Interactor->GetActorLocation().Z - Placement.Approach.GetLocation().Z) > 30.0f
		|| FVector::Dist(Interactor->GetActorLocation(), Placement.Seat.GetLocation()) > MaxSeatTransitionDistance)
	{
		return false;
	}

	return IsTransitionPathClear(Interactor, Target, Interactor->GetActorTransform(), Placement.Seat);
}

bool UTerInteractionAction_Rest::IsTransitionPathClear(const ATerCharacter* Interactor, AActor* Target,
	const FTransform& Start, const FTransform& End, FString* OutFailureReason)
{
	if (OutFailureReason)
	{
		OutFailureReason->Reset();
	}
	if (!IsValid(Interactor) || !IsValid(Target) || Start.ContainsNaN() || End.ContainsNaN())
	{
		if (OutFailureReason)
		{
			*OutFailureReason = TEXT("[InvalidTransitionInput] invalid character/rest actor or nonfinite path transform");
		}
		return false;
	}

	const UCapsuleComponent* Capsule = Interactor->GetCapsuleComponent();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerRestSeatTransition), false, Interactor);
	TArray<AActor*> IgnoredActors;
	GetRestCollisionActors(Target, IgnoredActors);
	Params.AddIgnoredActors(IgnoredActors);
	Interactor->GetAttachedActors(IgnoredActors, true, true);
	Params.AddIgnoredActors(IgnoredActors);
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		FMath::Max(1.0f, Capsule->GetScaledCapsuleRadius() - 2.0f),
		FMath::Max(1.0f, Capsule->GetScaledCapsuleHalfHeight() - 2.0f));
	UWorld* World = Interactor->GetWorld();
	if (World->OverlapBlockingTestByChannel(End.GetLocation(), End.GetRotation(),
		Capsule->GetCollisionObjectType(), Shape, Params, Responses))
	{
		if (OutFailureReason)
		{
			*OutFailureReason = TEXT("[SeatOverlap] seated capsule overlaps a blocker after excluding rest furniture");
			TArray<FOverlapResult> Overlaps;
			World->OverlapMultiByChannel(Overlaps, End.GetLocation(), End.GetRotation(),
				Capsule->GetCollisionObjectType(), Shape, Params, Responses);
			for (const FOverlapResult& Overlap : Overlaps)
			{
				if (Overlap.bBlockingHit)
				{
					*OutFailureReason += FString::Printf(TEXT("; Actor=%s Component=%s"),
						*GetPathNameSafe(Overlap.GetActor()), *GetNameSafe(Overlap.GetComponent()));
				}
			}
		}
		return false;
	}

	FHitResult Hit;
	if (World->SweepSingleByChannel(Hit, Start.GetLocation(), End.GetLocation(),
		End.GetRotation(), Capsule->GetCollisionObjectType(), Shape, Params, Responses))
	{
		if (OutFailureReason)
		{
			*OutFailureReason = FString::Printf(TEXT("[TransitionBlocked] Actor=%s Component=%s Start=%s End=%s Impact=%s Normal=%s StartPenetrating=%d PenetrationDepth=%.3f Time=%.3f"),
				*GetPathNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()),
				*Start.GetLocation().ToString(), *End.GetLocation().ToString(), *Hit.ImpactPoint.ToString(),
				*Hit.ImpactNormal.ToString(), int32(Hit.bStartPenetrating), Hit.PenetrationDepth, Hit.Time);
		}
		return false;
	}
	return true;
}

#if WITH_EDITOR
EDataValidationResult UTerInteractionAction_Rest::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	if (!FMath::IsFinite(ApproachAcceptanceRadius) || ApproachAcceptanceRadius <= 0.0f
		|| !FMath::IsFinite(MaxSeatTransitionDistance) || MaxSeatTransitionDistance < ApproachAcceptanceRadius)
	{
		Context.AddError(LOCTEXT("InvalidApproachSettings", "휴식 접근 거리와 허용 반경은 유효한 양수여야 하며 착석 전환 거리는 허용 반경 이상이어야 합니다."));
		Result = EDataValidationResult::Invalid;
	}
	if (SeatMode == ETerRestSeatMode::Chair && ChairSeats.IsEmpty())
	{
		Context.AddError(LOCTEXT("MissingChairSeats", "Chair 모드에는 ChairSeats 항목이 하나 이상 필요합니다. 접근점과 착석점을 설정하세요."));
		Result = EDataValidationResult::Invalid;
	}
	for (const FTerRestSeatDefinition& Seat : ChairSeats)
	{
		if (Seat.ApproachTransform.ContainsNaN() || Seat.SeatTransform.ContainsNaN())
		{
			Context.AddError(LOCTEXT("InvalidChairSeat", "의자의 접근점과 착석점은 유한한 값이어야 합니다."));
			Result = EDataValidationResult::Invalid;
		}
	}
	if (!FMath::IsFinite(CoverTimeout) || CoverTimeout <= 0.0f || !FMath::IsFinite(RevealTimeout) || RevealTimeout <= 0.0f
		|| !FMath::IsFinite(CenterSeatRadius) || CenterSeatRadius <= 0.0f || !FMath::IsFinite(CenterSeatHeightOffset)
		|| !FMath::IsFinite(CoveredHoldDuration) || CoveredHoldDuration < 0.0f)
	{
		Context.AddError(LOCTEXT("InvalidRestSettings", "휴식 위치는 유한한 값이어야 하며 반경과 안개 제한 시간은 0보다 커야 합니다."));
		Result = EDataValidationResult::Invalid;
	}
	if (!GetMontage() || !SeatedLoopMontage || !StandMontage)
	{
		Context.AddWarning(LOCTEXT("MissingRestMontages", "휴식의 앉기·앉은 루프·일어나기 몽타주를 모두 설정하세요. 미설정 단계는 생략합니다."));
	}
	if ((GetMontage() && !GetMontage()->HasRootMotion()) || (StandMontage && !StandMontage->HasRootMotion()))
	{
		Context.AddWarning(LOCTEXT("MissingRestRootMotion", "자연스러운 착석·기상 이동에는 root motion과 Ter.Rest.Seat / Ter.Rest.Exit Motion Warping 구간을 설정하세요. 미설정 시 종료 위치를 즉시 정렬합니다."));
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
