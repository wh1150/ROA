#include "TerGuardMotionData.h"

#include "Animation/AnimMontage.h"
#include "Combat/TerCombatGameplayTags.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "TerGuardMotionData"

UTerGuardMotionData::UTerGuardMotionData()
{
	AfterimageAttackStage = TerCombatGameplayTags::Reaction_Light;
	FRichCurve* SlowMotionCurve = PerfectGuardSlowMotionCurve.GetRichCurve();
	SlowMotionCurve->AddKey(0.0f, 0.2f);
	SlowMotionCurve->AddKey(0.4f, 0.2f);
	SlowMotionCurve->AddKey(1.0f, 1.0f);
	LightPerfectGuardSlowMotionCurve = PerfectGuardSlowMotionCurve;
}

#if WITH_EDITOR
EDataValidationResult UTerGuardMotionData::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	if (!AfterimagePoses.IsEmpty() && !AfterimageAttackStage.IsValid())
	{
		Context.AddError(LOCTEXT("MissingAfterimageStage", "AfterimageAttackStage is required when AfterimagePoses is set."));
		Result = EDataValidationResult::Invalid;
	}
	for (const FTerGuardAfterimagePose& Pose : AfterimagePoses)
	{
		if (!Pose.Montage || !FMath::IsFinite(Pose.StartTime) || !FMath::IsFinite(Pose.EndTime)
			|| Pose.StartTime < 0.0f || Pose.EndTime < Pose.StartTime || Pose.EndTime > Pose.Montage->GetPlayLength()
			|| Pose.Montage->SlotAnimTracks.Num() != 1 || Pose.Montage->SlotAnimTracks[0].AnimTrack.IsAdditive())
		{
			Context.AddError(LOCTEXT("InvalidAfterimagePose", "Afterimage poses require a non-additive, single-slot montage and a valid time range within it."));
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
	if (PerfectGuardMontages.IsEmpty())
	{
		Context.AddWarning(LOCTEXT("MissingPerfectGuardMontages", "PerfectGuardMontages is empty; a Perfect Guard plays no success animation."));
	}
	for (const UAnimMontage* Montage : PerfectGuardMontages)
	{
		if (!Montage)
		{
			Context.AddError(LOCTEXT("EmptyPerfectGuardMontage", "PerfectGuardMontages contains an unset montage."));
			Result = EDataValidationResult::Invalid;
			break;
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
