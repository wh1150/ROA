#include "Interaction/Action/TerInteractionAction_ActivateRestPoint.h"

#include "Character/TerCharacter.h"
#include "Interaction/TerInteractableActor.h"
#include "Interaction/TerRestPointPresenter.h"
#include "Interaction/TerRestTypes.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Progress/TerWorldProgressTags.h"
#include "World/Reset/TerWorldResetSubsystem.h"
#include "World/Reset/TerWorldResetTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInteractionAction_ActivateRestPoint)
#include UE_INLINE_GENERATED_CPP_BY_NAME(TerRestPointPresenter)

#define LOCTEXT_NAMESPACE "TerInteractionAction_ActivateRestPoint"

UTerInteractionAction_ActivateRestPoint::UTerInteractionAction_ActivateRestPoint()
{
	Verb = LOCTEXT("ActivateVerb", "활성화");
}

bool UTerInteractionAction_ActivateRestPoint::IsRestPointActive(const AActor* RestPoint)
{
	if (!IsValid(RestPoint))
	{
		return false;
	}

	if (const ATerInteractableActor* Interactable = Cast<ATerInteractableActor>(RestPoint))
	{
		for (const UTerInteractionAction* Action : Interactable->GetConfiguredInteractionActions())
		{
			const UTerInteractionAction_ActivateRestPoint* Activation = Cast<UTerInteractionAction_ActivateRestPoint>(Action);
			if (IsValid(Activation))
			{
				return Activation->bActivated;
			}
		}
	}

	return true;
}

bool UTerInteractionAction_ActivateRestPoint::CanExecute_Implementation(
	const ATerCharacter* Interactor, const AActor* Target) const
{
	const UTerWorldProgressComponent* Progress = ProgressComponent.Get();
	return !bActivated && IsValid(Interactor) && Interactor->HasAuthority()
		&& Interactor->GetPlayerState<ATerPlayerState>() && IsValid(Target) && TargetActor.Get() == Target
		&& Progress && Progress->IsPersistentParticipant() && Progress->IsProgressReady();
}

bool UTerInteractionAction_ActivateRestPoint::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	if (!CanExecute_Implementation(Interactor, Target) || !CanExecute(Interactor, Target))
	{
		return false;
	}

	UTerWorldProgressComponent* Progress = ProgressComponent.Get();
	if (!Progress || !IsValid(Interactor) || !IsValid(Target)
		|| TargetActor.Get() != Target || bActivated)
	{
		return false;
	}

	const TWeakObjectPtr<ATerPlayerState> PlayerState = Interactor->GetPlayerState<ATerPlayerState>();
	bActivated = true;
	if (!Progress->RecordCompleted())
	{
		bActivated = false;
		return false;
	}

	if (bActivated && TargetActor.Get() == Target)
	{
		PresentActivation(Target, false);
	}
	if (bActivated && TargetActor.Get() == Target && PlayerState.IsValid()
		&& UGameplayMessageSubsystem::HasInstance(Target))
	{
		FTerRestPointActivatedMessage Message;
		Message.PlayerState = PlayerState.Get();
		Message.RestPoint = Target;
		UGameplayMessageSubsystem::Get(Target).BroadcastMessage(TerPlayerTags::Message_Rest_PointActivated, Message);
	}

	return true;
}

void UTerInteractionAction_ActivateRestPoint::OnTargetBeginPlay(AActor* Target)
{
	if (!Target->HasAuthority())
	{
		return;
	}

	TargetActor = Target;
	UTerWorldProgressComponent* Progress = Target->FindComponentByClass<UTerWorldProgressComponent>();
	if (!Progress || Progress->GetProgressKey().Kind != TerWorldProgressTags::Kind_RestActivated)
	{
		ApplyProgressState(false, false);
		return;
	}

	ProgressComponent = Progress;
	Progress->OnProgressResolved.AddUniqueDynamic(this, &ThisClass::HandleProgressResolved);
	if (UGameplayMessageSubsystem::HasInstance(Target))
	{
		ResetListener = UGameplayMessageSubsystem::Get(Target).RegisterListener<FTerWorldResetMessage>(
			TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);
	}
	if (Progress->IsProgressReady())
	{
		ApplyProgressState(Progress->IsCompleted(), true);
	}
}

void UTerInteractionAction_ActivateRestPoint::OnTargetEndPlay()
{
	TargetActor.Reset();
	ResetListener.Unregister();
	if (UTerWorldProgressComponent* Progress = ProgressComponent.Get())
	{
		Progress->OnProgressResolved.RemoveDynamic(this, &ThisClass::HandleProgressResolved);
	}
	ProgressComponent.Reset();
}

void UTerInteractionAction_ActivateRestPoint::HandleProgressResolved(bool bCompleted)
{
	ApplyProgressState(bCompleted, false);
}

void UTerInteractionAction_ActivateRestPoint::HandleWorldReset(FGameplayTag, const FTerWorldResetMessage& Message)
{
	const AActor* Target = TargetActor.Get();
	const UTerWorldProgressComponent* Progress = ProgressComponent.Get();
	if (Target && Message.World == Target->GetWorld() && Progress && Progress->IsProgressReady())
	{
		ApplyProgressState(Progress->IsCompleted(), true);
	}
}

void UTerInteractionAction_ActivateRestPoint::ApplyProgressState(bool bCompleted, bool bReapplyPresentation)
{
	AActor* Target = TargetActor.Get();
	if (!Target)
	{
		return;
	}

	const bool bChanged = bActivated != bCompleted;
	bActivated = bCompleted;
	if (bChanged || (bCompleted && bReapplyPresentation))
	{
		PresentActivation(Target, true);
	}
}

void UTerInteractionAction_ActivateRestPoint::PresentActivation(AActor* Target, bool bImmediate) const
{
	if (Target->GetClass()->ImplementsInterface(UTerRestPointPresenter::StaticClass()))
	{
		ITerRestPointPresenter::Execute_OnRestPointActivated(Target, Target, bImmediate);
	}
}

#undef LOCTEXT_NAMESPACE
