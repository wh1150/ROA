#include "Camera/Sequence/TerSequenceCameraData.h"

#include "LevelSequence.h"
#include "MovieScene.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "TerSequenceCameraData"

bool UTerSequenceCameraData::ResolveProfilePath(FGameplayTag ProfileTag, FTerSequenceCameraPath& OutPath) const
{
	OutPath = FTerSequenceCameraPath();
	const FTerSequenceCameraProfile* Profile = FindProfile(ProfileTag);
	const UMovieScene* Scene = Profile && Profile->bUseProfilePath && Profile->IdleSequence ? Profile->IdleSequence->GetMovieScene() : nullptr;
	if (!Scene)
	{
		return false;
	}
	const TArray<FMovieSceneMarkedFrame>& Markers = Scene->GetMarkedFrames();
	if (Markers.Num() < 3 || Markers[0].Label != Markers.Last().Label)
	{
		return false;
	}
	TSet<FGameplayTag> SeenStops;
	for (int32 Index = 0; Index < Markers.Num(); ++Index)
	{
		const FGameplayTag StopTag = FGameplayTag::RequestGameplayTag(FName(*Markers[Index].Label), false);
		const FTerSequenceCameraProfile* StopProfile = FindProfile(StopTag);
		if (!StopProfile || !StopProfile->bUseProfilePath || StopProfile->IdleSequence != Profile->IdleSequence
			|| !Scene->GetPlaybackRange().Contains(Markers[Index].FrameNumber)
			|| (Index > 0 && Markers[Index].FrameNumber <= Markers[Index - 1].FrameNumber))
		{
			OutPath = FTerSequenceCameraPath();
			return false;
		}
		if (Index == 0)
		{
			OutPath.AnchorProfile = StopTag;
		}
		if (SeenStops.Contains(StopTag) && (Index != Markers.Num() - 1 || StopTag != OutPath.AnchorProfile))
		{
			OutPath = FTerSequenceCameraPath();
			return false;
		}
		SeenStops.Add(StopTag);
		if (StopTag == ProfileTag && OutPath.TargetIndex == INDEX_NONE)
		{
			OutPath.TargetIndex = Index;
		}
		OutPath.Stops.Add(FFrameRate::TransformTime(Markers[Index].FrameNumber,
			Scene->GetTickResolution(), Scene->GetDisplayRate()));
	}
	if (OutPath.TargetIndex == INDEX_NONE)
	{
		return false;
	}
	OutPath.Sequence = Profile->IdleSequence;
	return true;
}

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
	for (const TPair<FGameplayTag, FTerSequenceCameraProfile>& Pair : Profiles)
	{
		if (!Pair.Value.bUseProfilePath)
		{
			continue;
		}
		FTerSequenceCameraPath Path;
		if (!ResolveProfilePath(Pair.Key, Path))
		{
			Context.AddError(FText::Format(LOCTEXT("InvalidProfilePath", "순환 카메라 [{0}]의 프로필 마커·순서·재생 범위를 확인하세요."), FText::FromName(Pair.Key.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
	}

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
