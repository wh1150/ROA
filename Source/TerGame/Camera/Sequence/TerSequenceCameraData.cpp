#include "Camera/Sequence/TerSequenceCameraData.h"

#include "LevelSequence.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "TerSequenceCameraData"

const FTerSequenceCameraProfile* UTerSequenceCameraData::FindProfile(const FGameplayTag& ProfileTag) const
{
	return Profiles.Find(ProfileTag);
}

const FTerSequenceCameraTransition* UTerSequenceCameraData::FindTransition(
	const FGameplayTag& FromProfileTag,
	const FGameplayTag& ToProfileTag) const
{
	for (const FTerSequenceCameraTransition& Transition : Transitions)
	{
		if (Transition.FromProfileTag == FromProfileTag && Transition.ToProfileTag == ToProfileTag)
		{
			return &Transition;
		}
	}

	return nullptr;
}

#if WITH_EDITOR
EDataValidationResult UTerSequenceCameraData::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(
		Super::IsDataValid(Context),
		EDataValidationResult::Valid);
	TMap<FGameplayTag, TSet<FGameplayTag>> SeenTargetsBySource;

	for (int32 TransitionIndex = 0; TransitionIndex < Transitions.Num(); ++TransitionIndex)
	{
		const FTerSequenceCameraTransition& Transition = Transitions[TransitionIndex];
		if (!Transition.FromProfileTag.IsValid() || !Transition.ToProfileTag.IsValid())
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingTransitionProfile", "Transition [{0}] requires valid From and To profile tags."),
				FText::AsNumber(TransitionIndex)));
			Result = EDataValidationResult::Invalid;
		}

		if (!Transition.Sequence)
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingTransitionSequence", "Transition [{0}] requires a Level Sequence."),
				FText::AsNumber(TransitionIndex)));
			Result = EDataValidationResult::Invalid;
		}

		if (Transition.FromProfileTag.IsValid() && Transition.ToProfileTag.IsValid())
		{
			TSet<FGameplayTag>& SeenTargets = SeenTargetsBySource.FindOrAdd(Transition.FromProfileTag);
			if (SeenTargets.Contains(Transition.ToProfileTag))
			{
				Context.AddError(FText::Format(
					LOCTEXT("DuplicateTransition", "Transition [{0}] duplicates the pair ({1}, {2})."),
					FText::AsNumber(TransitionIndex),
					FText::FromName(Transition.FromProfileTag.GetTagName()),
					FText::FromName(Transition.ToProfileTag.GetTagName())));
				Result = EDataValidationResult::Invalid;
			}
			else
			{
				SeenTargets.Add(Transition.ToProfileTag);
			}
		}
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
