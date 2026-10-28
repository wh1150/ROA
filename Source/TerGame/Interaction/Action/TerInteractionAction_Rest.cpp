#include "Interaction/Action/TerInteractionAction_Rest.h"

#include "Character/TerCharacter.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Interaction/TerInteractable.h"
#include "Player/Abilities/TerGameplayAbility_Rest.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Save/TerSaveGameSubsystem.h"
#include "TerLogChannels.h"
#include "World/Progress/TerWorldProgressComponent.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInteractionAction_Rest)

#define LOCTEXT_NAMESPACE "TerInteractionAction_Rest"

UWorld* UTerRestEffect::GetWorld() const
{
	return HasAnyFlags(RF_ClassDefaultObject) || !GetOuter() ? nullptr : GetOuter()->GetWorld();
}

void UTerRestEffect::Apply_Implementation(ATerCharacter* Interactor, AActor* Target)
{
}

void UTerRestEffect_AutoSave::Apply_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	UWorld* World = IsValid(Target) ? Target->GetWorld() : GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UTerSaveGameSubsystem* SaveSubsystem = GameInstance ? GameInstance->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	if (!SaveSubsystem)
	{
		UE_LOG(LogTer, Warning, TEXT("Rest interaction '%s' failed: save subsystem is unavailable."), *GetNameSafe(Target));
		return;
	}

	if (!SaveSubsystem->RequestAutoSave())
	{
		UE_LOG(LogTer, Warning, TEXT("Rest interaction '%s' AutoSave request was rejected; see the save failure message for details."),
			*GetNameSafe(Target));
	}
}

void UTerRestEffect_RestorePlayer::Apply_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	ATerPlayerState* PlayerState = IsValid(Interactor) ? Interactor->GetPlayerState<ATerPlayerState>() : nullptr;
	if (!PlayerState || !PlayerState->HasAuthority())
	{
		return;
	}
	if (!PlayerState->RestoreForRestOrRespawn())
	{
		UE_LOG(LogTer, Warning, TEXT("Rest interaction '%s' could not complete player recovery."), *GetNameSafe(Target));
	}
}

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

bool UTerInteractionAction_Rest::StartSeated(ATerCharacter* Interactor, AActor* Target, bool bPerformRestProcessing)
{
	return UTerGameplayAbility_Rest::Start(Interactor, Target, this, bPerformRestProcessing
		? ETerRestStartMode::SeatedWithRestProcessing : ETerRestStartMode::SeatedPresentationOnly);
}

bool UTerInteractionAction_Rest::StartSeatedAtRestPoint(ATerCharacter* Interactor, AActor* Target, bool bPerformRestProcessing)
{
	if (!IsValid(Target) || !Target->GetClass()->ImplementsInterface(UTerInteractable::StaticClass()))
	{
		return false;
	}
	TArray<FTerInteractionOption> Options;
	ITerInteractable::Execute_GetInteractionOptions(Target, Interactor, Options);
	for (const FTerInteractionOption& Option : Options)
	{
		if (UTerInteractionAction_Rest* Action = Cast<UTerInteractionAction_Rest>(Option.Action); Action && Option.Target == Target)
		{
			return Action->StartSeated(Interactor, Target, bPerformRestProcessing);
		}
	}
	return false;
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

void UTerInteractionAction_Rest::ApplyAdditionalEffects(const ETerRestEffectTiming Timing, ATerCharacter* Interactor, AActor* Target)
{
	const UTerPlayerAbilitySystemComponent* ASC = IsValid(Interactor) ? Interactor->GetTerAbilitySystemComponent() : nullptr;
	for (UTerRestEffect* Effect : Effects)
	{
		if (!IsValid(Interactor) || !IsValid(Target) || !ASC || ASC->GetAvatarActor() != Interactor
			|| !ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Rest)
			|| ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
		{
			return;
		}
		// Built-in recovery/save belong to the fixed core sequence, including BP subclasses of these effects.
		if (IsValid(Effect) && !Effect->IsA<UTerRestEffect_AutoSave>() && !Effect->IsA<UTerRestEffect_RestorePlayer>()
			&& Effect->GetTiming() == Timing)
		{
			Effect->Apply(Interactor, Target);
		}
	}
}

#if WITH_EDITOR
EDataValidationResult UTerInteractionAction_Rest::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	if (!FMath::IsFinite(CoverTimeout) || CoverTimeout <= 0.0f || !FMath::IsFinite(RevealTimeout) || RevealTimeout <= 0.0f
		|| !FMath::IsFinite(CenterSeatRadius) || CenterSeatRadius <= 0.0f || !FMath::IsFinite(CenterSeatHeightOffset)
		|| ChairTransform.ContainsNaN())
	{
		Context.AddError(LOCTEXT("InvalidRestSettings", "휴식 위치는 유한한 값이어야 하며 반경과 안개 제한 시간은 0보다 커야 합니다."));
		Result = EDataValidationResult::Invalid;
	}
	if (!GetMontage() || !SeatedLoopMontage || !StandMontage)
	{
		Context.AddWarning(LOCTEXT("MissingRestMontages", "휴식의 앉기·앉은 루프·일어나기 몽타주를 모두 설정하세요. 미설정 단계는 생략합니다."));
	}
	for (const UTerRestEffect* Effect : Effects)
	{
		if (Effect && (Effect->IsA<UTerRestEffect_AutoSave>() || Effect->IsA<UTerRestEffect_RestorePlayer>()))
		{
			Context.AddWarning(LOCTEXT("LegacyCoreRestEffect", "AutoSave·RestorePlayer(하위 BP 포함)는 휴식 핵심 처리와 중복되어 실행하지 않습니다. Effects 배열에서 제거하세요."));
		}
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
