#include "TerCooperativeAttackPattern.h"

#include "Animation/AnimSequenceBase.h"

UTerCooperativeAttackPattern::UTerCooperativeAttackPattern()
{
	// Flat tangents at both ends give an ease in-out.
	FRichCurve& Alpha = *ReturnAlphaCurve.GetRichCurve();
	for (const float Time : {0.0f, 1.0f})
	{
		const FKeyHandle Key = Alpha.AddKey(Time, Time);
		Alpha.SetKeyInterpMode(Key, RCIM_Cubic);
		Alpha.SetKeyTangentMode(Key, RCTM_User);
	}
}

float UTerCooperativeAttackPattern::EvaluateReturnAlpha(float Time) const
{
	const FRichCurve* Curve = ReturnAlphaCurve.GetRichCurveConst();
	return Curve && Curve->GetNumKeys() > 0 ? Curve->Eval(Time) : FMath::SmoothStep(0.0f, 1.0f, Time);
}

float UTerCooperativeAttackPattern::GetSequenceDuration() const
{
	const UAnimSequenceBase* Sequence = Animation.Get();
	return Sequence ? Sequence->GetPlayLength() : 0.0f;
}

ETerCooperativeAttackLength UTerCooperativeAttackPattern::GetLengthCategory() const
{
	const float Duration = GetSequenceDuration();
	return Duration < 0.6f ? ETerCooperativeAttackLength::Short
		: Duration < 1.2f ? ETerCooperativeAttackLength::Medium : ETerCooperativeAttackLength::Long;
}

bool UTerCooperativeAttackPattern::IsUsable() const
{
	if (!Animation.Get() || OriginOffset.ContainsNaN() || !FMath::IsFinite(PreparationDuration) || PreparationDuration < 0.0f ||
		!FMath::IsFinite(DamageMultiplier) || DamageMultiplier < 0.0f || !FMath::IsFinite(PlayRate) || PlayRate < 0.01f)
	{
		return false;
	}
	const float Duration = GetSequenceDuration();
	if (!FMath::IsFinite(Duration) || Duration <= 0.0f)
	{
		return false;
	}
	return FMath::IsFinite(ReturnDuration) && ReturnDuration >= 0.01f;
}

void UTerCooperativeAttackPattern::GetAnimationPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	for (const TSoftObjectPtr<UAnimSequenceBase>& Sequence : {Animation, PreparationPoseOverride})
	{
		if (!Sequence.IsNull())
		{
			OutPaths.AddUnique(Sequence.ToSoftObjectPath());
		}
	}
}
