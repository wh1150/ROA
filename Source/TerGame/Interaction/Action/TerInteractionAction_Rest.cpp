#include "Interaction/Action/TerInteractionAction_Rest.h"

#include "Character/TerCharacter.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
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

FTransform UTerInteractionAction_Rest::GetSeatTransform(const ATerCharacter* Interactor, const AActor* Target) const
{
	if (SeatMode == ETerRestSeatMode::Chair)
	{
		const FTransform WorldSeat = ChairTransform * Target->GetActorTransform();
		return FTransform(FRotator(0.0, WorldSeat.Rotator().Yaw, 0.0), WorldSeat.GetLocation());
	}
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

#if WITH_EDITOR
EDataValidationResult UTerInteractionAction_Rest::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	if (!FMath::IsFinite(CoverTimeout) || CoverTimeout <= 0.0f || !FMath::IsFinite(RevealTimeout) || RevealTimeout <= 0.0f
		|| !FMath::IsFinite(CenterSeatRadius) || CenterSeatRadius <= 0.0f || !FMath::IsFinite(CenterSeatHeightOffset)
		|| !FMath::IsFinite(CoveredHoldDuration) || CoveredHoldDuration < 0.0f || ChairTransform.ContainsNaN())
	{
		Context.AddError(LOCTEXT("InvalidRestSettings", "휴식 위치는 유한한 값이어야 하며 반경과 안개 제한 시간은 0보다 커야 합니다."));
		Result = EDataValidationResult::Invalid;
	}
	if (!GetMontage() || !SeatedLoopMontage || !StandMontage)
	{
		Context.AddWarning(LOCTEXT("MissingRestMontages", "휴식의 앉기·앉은 루프·일어나기 몽타주를 모두 설정하세요. 미설정 단계는 생략합니다."));
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
