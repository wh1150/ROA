#include "World/Spawn/TerSpawnAppearance_SpawnAnim.h"

#include "LevelSequence.h"
#include "MovieScene.h"
#include "World/DropPod/TerDropPod.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

bool UTerSpawnAppearance_SpawnAnim::StartAppearance(APawn* Enemy, FSimpleDelegate OnFinished) const
{
	if (ATerDropPod* Pod = Cast<ATerDropPod>(Enemy))
	{
		return Pod->BeginAppearance(*this, MoveTemp(OnFinished), false);
	}

	return false;
}

void UTerSpawnAppearance_SpawnAnim::SkipAppearance(APawn* Enemy) const
{
	if (ATerDropPod* Pod = Cast<ATerDropPod>(Enemy))
	{
		Pod->BeginAppearance(*this, FSimpleDelegate(), true);
	}
}

void UTerSpawnAppearance_SpawnAnim::OnAppearanceTimedOut(APawn* Enemy) const
{
	if (ATerDropPod* Pod = Cast<ATerDropPod>(Enemy))
	{
		Pod->HandleAppearanceTimeout();
	}
}

float UTerSpawnAppearance_SpawnAnim::PickStartDelay() const
{
	const float Min = FMath::IsFinite(MinRandomDelay) ? FMath::Max(0.0f, MinRandomDelay) : 0.0f;
	const float Max = FMath::IsFinite(MaxRandomDelay) ? FMath::Max(Min, MaxRandomDelay) : Min;
	return FMath::FRandRange(Min, Max);
}

FRotator UTerSpawnAppearance_SpawnAnim::PickRotationOffset() const
{
	FRotator PickedRotation = FRotator::ZeroRotator;
	const float PitchRange = FMath::IsFinite(RandomRotation.Pitch) ? FMath::Clamp(RandomRotation.Pitch, 0.0f, 180.0f) : 0.0f;
	const float YawRange = FMath::IsFinite(RandomRotation.Yaw) ? FMath::Clamp(RandomRotation.Yaw, 0.0f, 180.0f) : 0.0f;
	const float RollRange = FMath::IsFinite(RandomRotation.Roll) ? FMath::Clamp(RandomRotation.Roll, 0.0f, 180.0f) : 0.0f;
	PickedRotation.Pitch = PitchRange > 0.0f ? FMath::FRandRange(-PitchRange, PitchRange) : 0.0f;
	PickedRotation.Yaw = YawRange > 0.0f ? FMath::FRandRange(-YawRange, YawRange) : 0.0f;
	PickedRotation.Roll = RollRange > 0.0f ? FMath::FRandRange(-RollRange, RollRange) : 0.0f;
	
	return PickedRotation;
}

#if WITH_EDITOR
EDataValidationResult UTerSpawnAppearance_SpawnAnim::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	if (!Sequence)
	{
		Context.AddError(NSLOCTEXT("TerSpawnAppearance", "MissingSpawnSequence", "Spawn animation requires a Level Sequence."));
		return EDataValidationResult::Invalid;
	}

	if (MinRandomDelay > MaxRandomDelay)
	{
		Context.AddError(NSLOCTEXT("TerSpawnAppearance", "InvalidRandomDelay", "MinRandomDelay must not exceed MaxRandomDelay."));
		Result = EDataValidationResult::Invalid;
	}

	if (const UMovieScene* MovieScene = Sequence->GetMovieScene())
	{
		const TRange<FFrameNumber> Range = MovieScene->GetPlaybackRange();
		const double SequenceSeconds = Range.HasLowerBound() && Range.HasUpperBound()
			? MovieScene->GetTickResolution().AsSeconds(Range.Size<FFrameNumber>())
			: 0.0;
		if (MaxDuration < MaxRandomDelay + SequenceSeconds)
		{
			Context.AddWarning(FText::Format(NSLOCTEXT("TerSpawnAppearance", "ShortMaxDurationForDelay",
				"MaxDuration ({0} s) is shorter than MaxRandomDelay + sequence length ({1} s); the timeout can cut the appearance short."),
				FText::AsNumber(MaxDuration), FText::AsNumber(MaxRandomDelay + SequenceSeconds)));
		}
	}

	return Result;
}
#endif
