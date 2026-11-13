#include "TerGuardMotionData.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "TerGuardMotionData"

UTerGuardMotionData::UTerGuardMotionData()
{
	FRichCurve* SlowMotionCurve = PerfectGuardSlowMotionCurve.GetRichCurve();
	SlowMotionCurve->AddKey(0.0f, 0.2f);
	SlowMotionCurve->AddKey(0.4f, 0.2f);
	SlowMotionCurve->AddKey(1.0f, 1.0f);
	MovingPerfectGuardSlowMotionCurve = PerfectGuardSlowMotionCurve;
}

bool UTerGuardMotionData::AllowsMovingParry(const FGameplayTag ReactionTag) const
{
	static const FGameplayTag ReactionRoot = FGameplayTag::RequestGameplayTag(TEXT("Ter.Combat.Reaction"));
	if (!ReactionTag.MatchesTag(ReactionRoot))
	{
		return false;
	}
	for (const FGameplayTag Target : MovingParryAttackTags)
	{
		if (Target.MatchesTag(ReactionRoot) && ReactionTag.MatchesTag(Target))
		{
			return true;
		}
	}
	return false;
}

#if WITH_EDITOR
EDataValidationResult UTerGuardMotionData::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	static const FGameplayTag ReactionRoot = FGameplayTag::RequestGameplayTag(TEXT("Ter.Combat.Reaction"));
	for (const FGameplayTag Tag : MovingParryAttackTags)
	{
		if (!Tag.MatchesTag(ReactionRoot))
		{
			Context.AddError(LOCTEXT("InvalidMovingParryReaction", "Moving Parry Reaction Tags must belong to Ter.Combat.Reaction."));
			Result = EDataValidationResult::Invalid;
		}
	}
	if (!StartMontage)
	{
		Context.AddError(LOCTEXT("MissingStartMontage", "StartMontage is required to start guarding."));
		Result = EDataValidationResult::Invalid;
	}
	if (!EndMontage)
	{
		Context.AddError(LOCTEXT("MissingEndMontage", "EndMontage is required to release guard."));
		Result = EDataValidationResult::Invalid;
	}
	for (const TArray<TObjectPtr<UAnimMontage>>* Group :
		{ &PerfectGuardLeftMontages, &PerfectGuardRightMontages, &MovingPerfectGuardLeftMontages, &MovingPerfectGuardRightMontages })
	{
		if (Group->IsEmpty())
		{
			Context.AddWarning(LOCTEXT("MissingPerfectGuardGroup", "A Perfect Guard Left/Right group is empty; that group plays no animation."));
		}
		for (const UAnimMontage* Montage : *Group)
		{
			if (!Montage)
			{
				Context.AddError(LOCTEXT("EmptyPerfectGuardMontage", "A Perfect Guard Left/Right group contains an unset montage."));
				Result = EDataValidationResult::Invalid;
				break;
			}
		}
	}
	if (GuardHitMontages.IsEmpty())
	{
		Context.AddWarning(LOCTEXT("MissingGuardHitMontages", "GuardHitMontages is empty; a guarded hit causes no guard stun."));
	}
	for (const UAnimMontage* Montage : GuardHitMontages)
	{
		if (!Montage)
		{
			Context.AddError(LOCTEXT("EmptyGuardHitMontage", "GuardHitMontages contains an unset montage."));
			Result = EDataValidationResult::Invalid;
			break;
		}
	}
	for (const UAnimMontage* Montage : LightGuardHitMontages)
	{
		if (!Montage)
		{
			Context.AddError(LOCTEXT("EmptyLightGuardHitMontage", "LightGuardHitMontages contains an unset montage."));
			Result = EDataValidationResult::Invalid;
			break;
		}
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
