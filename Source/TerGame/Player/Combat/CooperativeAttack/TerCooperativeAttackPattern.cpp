#include "TerCooperativeAttackPattern.h"

#include "LevelSequence.h"
#include "MovieScene.h"

UTerCooperativeAttackPattern::UTerCooperativeAttackPattern()
{
	PreparationTransforms = {
		FTransform(FRotator::ZeroRotator, FVector(-150.0, -100.0, 50.0)),
		FTransform(FRotator::ZeroRotator, FVector(-150.0, 100.0, 50.0)),
		FTransform(FRotator(-30.0, 0.0, 0.0), FVector(-130.0, 0.0, 130.0))
	};
	Hits.AddDefaulted();
}

bool UTerCooperativeAttackPattern::IsUsable() const
{
	const UMovieScene* MovieScene = Sequence ? Sequence->GetMovieScene() : nullptr;
	if (!MovieScene || PreparationTransforms.Num() != TerCooperativeAttack::BitCount ||
		OriginOffset.ContainsNaN() || !FMath::IsFinite(PreparationDuration) || PreparationDuration < 0.0f ||
		!FMath::IsFinite(FixedDamage) || FixedDamage < 0.0f)
	{
		return false;
	}
	const TRange<FFrameNumber> Range = MovieScene->GetPlaybackRange();
	if (!Range.HasLowerBound() || !Range.HasUpperBound() || Range.IsEmpty())
	{
		return false;
	}
	const double Duration = (Range.GetUpperBoundValue() - Range.GetLowerBoundValue()).Value /
		MovieScene->GetTickResolution().AsDecimal();
	for (int32 Index = 0; Index < TerCooperativeAttack::BitCount; ++Index)
	{
		if (PreparationTransforms[Index].ContainsNaN() ||
			Sequence->FindBindingsByTag(TerCooperativeAttack::BitBindingTags[Index]).IsEmpty())
		{
			return false;
		}
	}
	for (const FTerCooperativeAttackHit& Hit : Hits)
	{
		if (!FMath::IsFinite(Hit.Time) || Hit.Time < 0.0f || Hit.Time > Duration ||
			Hit.Location.ContainsNaN() || Hit.Rotation.ContainsNaN() ||
			(Hit.Shape == ETerAttackAreaShape::Sphere && (!FMath::IsFinite(Hit.Radius) || Hit.Radius <= 0.0f)) ||
			(Hit.Shape == ETerAttackAreaShape::Box && (Hit.BoxSize.ContainsNaN() || Hit.BoxSize.GetMin() <= 0.0)))
		{
			return false;
		}
	}
	return true;
}
