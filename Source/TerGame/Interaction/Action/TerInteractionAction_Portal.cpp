#include "Interaction/Action/TerInteractionAction_Portal.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Player/Abilities/TerGameplayAbility_Portal.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"

UTerInteractionAction_Portal::UTerInteractionAction_Portal()
{
	Verb = NSLOCTEXT("TerInteractionAction_Portal", "PortalVerb", "이동");
}

bool UTerInteractionAction_Portal::TryGetDestination(const ATerCharacter* Interactor, const AActor* Target, FTransform& OutTransform) const
{
	if (!IsValid(Interactor) || !IsValid(Target) || Target->IsActorBeingDestroyed()
		|| Target->GetWorld() != Interactor->GetWorld() || DestinationTransform.ContainsNaN())
	{
		return false;
	}

	const FTransform Floor = DestinationTransform * Target->GetActorTransform();
	const FVector Location = Floor.GetLocation()
		+ FVector(0.0, 0.0, Interactor->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	OutTransform = FTransform(FRotator(0.0, Floor.Rotator().Yaw, 0.0), Location);
	return !OutTransform.ContainsNaN();
}

bool UTerInteractionAction_Portal::CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const
{
	const UTerPlayerAbilitySystemComponent* ASC = IsValid(Interactor) ? Interactor->GetTerAbilitySystemComponent() : nullptr;
	FTransform Destination;
	return ASC && Interactor->HasAuthority() && Interactor->IsLocallyControlled()
		&& ASC->GetAvatarActor() == Interactor && IsValid(Target) && Target->GetWorld() == Interactor->GetWorld()
		&& !ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Portal)
		&& !ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Rest)
		&& !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)
		&& FMath::IsFinite(CoverTimeout) && CoverTimeout > 0.0f
		&& FMath::IsFinite(RevealTimeout) && RevealTimeout > 0.0f
		&& FMath::IsFinite(CoveredHoldDuration) && CoveredHoldDuration >= 0.0f
		&& TryGetDestination(Interactor, Target, Destination);
}

ETerInteractionExecutionMode UTerInteractionAction_Portal::GetExecutionMode() const
{
	return ETerInteractionExecutionMode::Delegated;
}

bool UTerInteractionAction_Portal::ShouldBroadcastCompleted() const
{
	return false;
}

bool UTerInteractionAction_Portal::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	if (!CanExecute(Interactor, Target))
	{
		return false;
	}

	const bool bStarted = UTerGameplayAbility_Portal::Start(Interactor, Target, this);
	if (!bStarted)
	{
		UE_LOG(LogTer, Warning, TEXT("Portal '%s': could not start portal ability."), *GetNameSafe(Target));
	}

	return bStarted;
}
