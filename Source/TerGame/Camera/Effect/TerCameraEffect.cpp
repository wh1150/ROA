#include "Camera/Effect/TerCameraEffect.h"

#include "Camera/TerCameraTags.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "Curves/CurveFloat.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "UObject/UnrealType.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCameraEffect)

UTerCameraSettings::UTerCameraSettings()
{
	RequestKindOrder =
	{
		TerCameraTags::Request_CompanionAim,
		TerCameraTags::Request_Execution,
		TerCameraTags::Request_QTE,
		TerCameraTags::Request_UI,
		TerCameraTags::Request_Death,
		TerCameraTags::Request_Fixed,
		TerCameraTags::Request_Rest,
		TerCameraTags::Request_BossPattern,
		TerCameraTags::Request_LockOn,
		TerCameraTags::Request_Combat,
		TerCameraTags::Request_Exploration
	};
	StateOrder =
	{
		TerCameraTags::Profile_Combat_Player_Charge,
		TerCameraTags::Profile_NonCombat_Player_Sprint
	};
}

#if WITH_EDITOR
void UTerCameraSettings::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	const FName PropertyName = PropertyChangedEvent.GetMemberPropertyName();
	if (PropertyName != GET_MEMBER_NAME_CHECKED(UTerCameraSettings, RequestKindOrder)
		&& PropertyName != GET_MEMBER_NAME_CHECKED(UTerCameraSettings, StateOrder))
	{
		return;
	}

	const TArray<FGameplayTag>& Order = PropertyName == GET_MEMBER_NAME_CHECKED(UTerCameraSettings, RequestKindOrder)
		? RequestKindOrder : StateOrder;
	for (int32 Index = 0; Index < Order.Num(); ++Index)
	{
		if (!Order[Index].IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("Ter Camera %s[%d] is empty and cannot participate in selection."),
				*PropertyName.ToString(), Index);
		}
		else if (Order.IndexOfByKey(Order[Index]) != Index)
		{
			UE_LOG(LogTemp, Warning, TEXT("Ter Camera %s[%d] duplicates %s; the first position takes precedence."),
				*PropertyName.ToString(), Index, *Order[Index].ToString());
		}
	}
}
#endif

void UTerCameraSettings::GetPreloadAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	for (const FSoftObjectPath& Path : { EffectSet.ToSoftObjectPath(), ScreenEffectLibrary.ToSoftObjectPath(), PreloadMovementProfile.ToSoftObjectPath() })
	{
		if (Path.IsValid())
		{
			OutPaths.AddUnique(Path);
		}
	}
}

#define LOCTEXT_NAMESPACE "TerCameraEffect"

namespace TerCameraEffectPrivate
{
	float GetCurveDuration(const UCurveFloat* Curve)
	{
		if (!Curve)
		{
			return 0.0f;
		}

		float MinimumTime = 0.0f;
		float MaximumTime = 0.0f;
		Curve->FloatCurve.GetTimeRange(MinimumTime, MaximumTime);
		return FMath::Max(0.0f, MaximumTime - MinimumTime);
	}

	bool IsNamedChildOf(const FGameplayTag EffectTag, const FGameplayTag ParentTag)
	{
		return EffectTag.IsValid() && EffectTag != ParentTag && EffectTag.MatchesTag(ParentTag);
	}
}

const FTerCameraFieldOfViewEffect* UTerCameraEffectSet::FindFieldOfViewEffect(const FGameplayTag EffectTag) const
{
	return TerCameraEffectPrivate::IsNamedChildOf(EffectTag, TerCameraTags::Effect_FOV)
		? FieldOfViewEffects.Find(EffectTag)
		: nullptr;
}

const FTerCameraEmphasisZoomEffect* UTerCameraEffectSet::FindZoomEffect(const FGameplayTag EffectTag) const
{
	return TerCameraEffectPrivate::IsNamedChildOf(EffectTag, TerCameraTags::Effect_Zoom)
		? ZoomEffects.Find(EffectTag)
		: nullptr;
}

const FTerCameraShakeEffect* UTerCameraEffectSet::FindShakeEffect(const FGameplayTag EffectTag) const
{
	return TerCameraEffectPrivate::IsNamedChildOf(EffectTag, TerCameraTags::Effect_Shake)
		? ShakeEffects.Find(EffectTag)
		: nullptr;
}

const FTerCameraOffsetEffect* UTerCameraEffectSet::FindOffsetEffect(const FGameplayTag EffectTag) const
{
	return TerCameraEffectPrivate::IsNamedChildOf(EffectTag, TerCameraTags::Effect_Offset)
		? OffsetEffects.Find(EffectTag)
		: nullptr;
}

const FTerCameraAlignEffect* UTerCameraEffectSet::FindAlignEffect(const FGameplayTag EffectTag) const
{
	return TerCameraEffectPrivate::IsNamedChildOf(EffectTag, TerCameraTags::Effect_Align)
		? AlignEffects.Find(EffectTag)
		: nullptr;
}

float UTerCameraEffectSet::ResolveDuration(const FTerCameraAlignEffect& Effect) const
{
	return Effect.Duration > 0.0f
		? Effect.Duration
		: TerCameraEffectPrivate::GetCurveDuration(Effect.Curve);
}

float UTerCameraEffectSet::ResolveDuration(const FTerCameraOffsetEffect& Effect) const
{
	return Effect.Duration > 0.0f
		? Effect.Duration
		: TerCameraEffectPrivate::GetCurveDuration(Effect.Curve);
}

float UTerCameraEffectSet::ResolveDuration(const FTerCameraFieldOfViewEffect& Effect) const
{
	return Effect.Duration > 0.0f
		? Effect.Duration
		: TerCameraEffectPrivate::GetCurveDuration(Effect.Curve);
}

float UTerCameraEffectSet::ResolveDuration(const FTerCameraEmphasisZoomEffect& Effect) const
{
	return Effect.Duration > 0.0f
		? Effect.Duration
		: FMath::Max(
			TerCameraEffectPrivate::GetCurveDuration(Effect.DollyCurve),
			TerCameraEffectPrivate::GetCurveDuration(Effect.RotationWeightCurve));
}

float UTerCameraEffectSet::EvaluateCurve(const UCurveFloat* Curve, const float ElapsedTime, const float Duration)
{
	if (!Curve)
	{
		return 0.0f;
	}

	float MinimumTime = 0.0f;
	float MaximumTime = 0.0f;
	Curve->FloatCurve.GetTimeRange(MinimumTime, MaximumTime);
	const float PlaybackAlpha = Duration > 0.0f
		? FMath::Clamp(ElapsedTime / Duration, 0.0f, 1.0f)
		: 0.0f;
	return Curve->GetFloatValue(FMath::Lerp(MinimumTime, MaximumTime, PlaybackAlpha));
}

#if WITH_EDITOR
EDataValidationResult UTerCameraEffectSet::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(
		Super::IsDataValid(Context),
		EDataValidationResult::Valid);
	if (MinimumFieldOfView <= 0.0f || MaximumFieldOfView <= MinimumFieldOfView)
	{
		Context.AddError(LOCTEXT("InvalidFieldOfViewLimits", "Camera effect FOV limits must satisfy 0 < Minimum < Maximum."));
		Result = EDataValidationResult::Invalid;
	}

	for (const TPair<FGameplayTag, FTerCameraFieldOfViewEffect>& Entry : FieldOfViewEffects)
	{
		const FGameplayTag EffectTag = Entry.Key;
		const FTerCameraFieldOfViewEffect& Effect = Entry.Value;
		if (!TerCameraEffectPrivate::IsNamedChildOf(EffectTag, TerCameraTags::Effect_FOV))
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidFieldOfViewTag", "Field-of-view effect tag '{0}' must be a named child of Ter.Camera.Effect.FOV."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
		if (Effect.Duration < 0.0f)
		{
			Context.AddError(FText::Format(
				LOCTEXT("NegativeFieldOfViewDuration", "Field-of-view effect '{0}' has a negative duration."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
		if (!Effect.Curve)
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingFOVCurve", "FOV effect '{0}' requires a curve."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
		if (ResolveDuration(Effect) <= 0.0f)
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingFieldOfViewDuration", "FOV effect '{0}' needs a positive duration or a curve with a positive time range."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
	}

	for (const TPair<FGameplayTag, FTerCameraEmphasisZoomEffect>& Entry : ZoomEffects)
	{
		const FGameplayTag EffectTag = Entry.Key;
		const FTerCameraEmphasisZoomEffect& Effect = Entry.Value;
		if (!TerCameraEffectPrivate::IsNamedChildOf(EffectTag, TerCameraTags::Effect_Zoom))
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidZoomTag", "Zoom effect tag '{0}' must be a named child of Ter.Camera.Effect.Zoom."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
		if (Effect.Duration < 0.0f)
		{
			Context.AddError(FText::Format(
				LOCTEXT("NegativeZoomDuration", "Zoom effect '{0}' has a negative duration."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
		if (!Effect.DollyCurve || !Effect.RotationWeightCurve)
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingZoomCurve", "Zoom effect '{0}' requires both dolly and rotation-weight curves."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
		if (Effect.DollyDistance < 0.0f && Effect.CollisionSweepRadius <= 0.0f)
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingBackwardDollySweep", "Zoom effect '{0}' moves backward and requires a positive collision sweep radius."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
		if (ResolveDuration(Effect) <= 0.0f)
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingZoomDuration", "Zoom effect '{0}' needs a positive duration or a curve with a positive time range."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
	}

	for (const TPair<FGameplayTag, FTerCameraOffsetEffect>& Entry : OffsetEffects)
	{
		const FGameplayTag EffectTag = Entry.Key;
		const FTerCameraOffsetEffect& Effect = Entry.Value;
		if (!TerCameraEffectPrivate::IsNamedChildOf(EffectTag, TerCameraTags::Effect_Offset))
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidOffsetTag", "Offset effect tag '{0}' must be a named child of Ter.Camera.Effect.Offset."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
		if (ResolveDuration(Effect) <= 0.0f)
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingOffsetDuration", "Offset effect '{0}' needs a positive duration or a curve with a positive time range."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
		if (Effect.CollisionSweepRadius <= 0.0f)
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingOffsetSweep", "Offset effect '{0}' requires a positive collision sweep radius."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
	}

	for (const TPair<FGameplayTag, FTerCameraAlignEffect>& Entry : AlignEffects)
	{
		const FGameplayTag EffectTag = Entry.Key;
		if (!TerCameraEffectPrivate::IsNamedChildOf(EffectTag, TerCameraTags::Effect_Align))
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidAlignTag", "Align effect tag '{0}' must be a named child of Ter.Camera.Effect.Align."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
		if (ResolveDuration(Entry.Value) <= 0.0f)
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingAlignDuration", "Align effect '{0}' needs a positive duration or a curve with a positive time range."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
	}

	for (const TPair<FGameplayTag, FTerCameraShakeEffect>& Entry : ShakeEffects)
	{
		const FGameplayTag EffectTag = Entry.Key;
		const FTerCameraShakeEffect& Effect = Entry.Value;
		if (!TerCameraEffectPrivate::IsNamedChildOf(EffectTag, TerCameraTags::Effect_Shake))
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidShakeTag", "Shake effect tag '{0}' must be a named child of Ter.Camera.Effect.Shake."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
		if (!Effect.ShakeClass)
		{
			Context.AddError(FText::Format(
				LOCTEXT("MissingShakeClass", "Shake effect '{0}' requires a camera shake class."),
				FText::FromName(EffectTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
	}

	return Result;
}
#endif

bool FTerCameraEffectRuntime::Play(const FGameplayTag EffectTag, const float Duration)
{
	if (bBlocked || !EffectTag.IsValid() || Duration <= 0.0f)
	{
		return false;
	}

	FPlaybackState& State = ActiveEffects.FindOrAdd(EffectTag);
	State.ElapsedTime = 0.0f;
	State.Duration = Duration;
	return true;
}

void FTerCameraEffectRuntime::Stop(const FGameplayTag EffectTag)
{
	ActiveEffects.Remove(EffectTag);
}

void FTerCameraEffectRuntime::Advance(const float DeltaTime)
{
	if (bBlocked)
	{
		return;
	}

	for (auto It = ActiveEffects.CreateIterator(); It; ++It)
	{
		FPlaybackState& State = It.Value();
		State.ElapsedTime += FMath::Max(0.0f, DeltaTime);
		if (State.ElapsedTime > State.Duration)
		{
			It.RemoveCurrent();
		}
	}
}

void FTerCameraEffectRuntime::Clear()
{
	ActiveEffects.Reset();
}

void FTerCameraEffectRuntime::SetBlocked(const bool bInBlocked)
{
	bBlocked = bInBlocked;
	if (bBlocked)
	{
		Clear();
	}
}

bool FTerCameraEffectRuntime::IsActive(const FGameplayTag EffectTag) const
{
	return ActiveEffects.Contains(EffectTag);
}

float FTerCameraEffectRuntime::GetElapsedTime(const FGameplayTag EffectTag) const
{
	const FPlaybackState* State = ActiveEffects.Find(EffectTag);
	return State ? State->ElapsedTime : 0.0f;
}

void FTerCameraEffectRuntime::GetActiveTags(TArray<FGameplayTag>& OutEffectTags) const
{
	ActiveEffects.GetKeys(OutEffectTags);
	OutEffectTags.Sort([](const FGameplayTag& Left, const FGameplayTag& Right)
	{
		return Left.ToString() < Right.ToString();
	});
}

float FTerCameraEffectRuntime::ClampFieldOfView(
	const float BaseFieldOfView,
	const float TotalOffset,
	const float Minimum,
	const float Maximum)
{
	const float EffectiveMinimum = FMath::Min(Minimum, BaseFieldOfView);
	const float EffectiveMaximum = FMath::Max(Maximum, BaseFieldOfView);
	return FMath::Clamp(BaseFieldOfView + TotalOffset, EffectiveMinimum, EffectiveMaximum);
}

#undef LOCTEXT_NAMESPACE
