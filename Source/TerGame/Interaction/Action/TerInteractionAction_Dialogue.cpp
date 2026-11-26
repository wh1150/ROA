#include "Interaction/Action/TerInteractionAction_Dialogue.h"

#include "Character/TerCharacter.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInteractionAction_Dialogue)

#define LOCTEXT_NAMESPACE "TerInteractionAction_Dialogue"

UTerInteractionAction_Dialogue::UTerInteractionAction_Dialogue()
{
	Verb = LOCTEXT("TalkVerb", "대화");
}

bool UTerInteractionAction_Dialogue::CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const
{
	return IsValid(Interactor)
		&& IsValid(Target)
		&& !Script.IsNull()
		&& IsValid(Cast<APlayerController>(Interactor->GetController()));
}

bool UTerInteractionAction_Dialogue::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	if (!CanExecute(Interactor, Target))
	{
		return false;
	}

	UWorld* World = Target->GetWorld();
	UTerDialoguePlaybackSubsystem* DialogueSubsystem = World
		? World->GetSubsystem<UTerDialoguePlaybackSubsystem>()
		: nullptr;
	if (!DialogueSubsystem)
	{
		UE_LOG(LogTer, Warning, TEXT("Dialogue interaction '%s' failed: playback subsystem is unavailable."), *GetNameSafe(Target));
		return false;
	}

	FTerDialoguePlayRequest Request;
	Request.Script = Script;
	Request.Policy = Policy;
	Request.TargetActor = Target;
	Request.Player = CastChecked<APlayerController>(Interactor->GetController());
	UTerDialoguePlaybackSession* Session = DialogueSubsystem->PlayDialogue(Request);
	if (!Session)
	{
		UE_LOG(LogTer, Warning, TEXT("Dialogue interaction '%s' failed: playback request was rejected."), *GetNameSafe(Target));
		return false;
	}

	Session->OnFinished.AddUniqueDynamic(this, &ThisClass::HandleDialogueFinished);
	return true;
}

void UTerInteractionAction_Dialogue::HandleDialogueFinished(const ETerDialoguePlaybackState State, const FText Error)
{
	if (State == ETerDialoguePlaybackState::Failed)
	{
		UE_LOG(LogTer, Warning, TEXT("Dialogue interaction '%s' failed: %s"),
			*GetNameSafe(GetTypedOuter<AActor>()), *Error.ToString());
	}
}

#undef LOCTEXT_NAMESPACE
