#include "Camera/ScreenEffect/TerScreenEffectPostProcess.h"

#include "Materials/MaterialInterface.h"
#include "Camera/ScreenEffect/TerScreenEffectRuntime.h"
#include "Camera/TerPlayerCameraManager.h"
#include "Curves/CurveFloat.h"

float TerScreenEffectPostProcess::SampleCurve(const UCurveFloat* Curve, float Progress, float DefaultValue)
{
	if (!Curve)
	{
		return DefaultValue;
	}

	float MinimumTime = 0.0f;
	float MaximumTime = 0.0f;
	Curve->FloatCurve.GetTimeRange(MinimumTime, MaximumTime);
	const float Value = Curve->GetFloatValue(FMath::Lerp(MinimumTime, MaximumTime,
		FMath::Clamp(Progress, 0.0f, 1.0f)));
	if (!FMath::IsFinite(Value))
	{
		return 0.0f;
	}
	return Value;
}

float TerScreenEffectPostProcess::EvaluateWeight(const UCurveFloat* Curve, float Progress, float ElementWeight)
{
	if (!FMath::IsFinite(ElementWeight) || ElementWeight <= 0.0f)
	{
		return 0.0f;
	}
	return FMath::Clamp(SampleCurve(Curve, Progress, 1.0f) * ElementWeight, 0.0f, 1.0f);
}

void UTerScreenEffectPostProcess::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
	const float Weight = TerScreenEffectPostProcess::EvaluateWeight(WeightCurve, State.Sample, GetOutputWeight(Context, State));
	if (!Context.Camera || Weight <= 0.0f || !Settings.WeightedBlendables.Array.IsEmpty())
	{
		return;
	}

	// AddCachedPPBlend copies the settings; its legacy API takes a mutable reference.
	Context.Camera->AddCachedPPBlend(const_cast<FPostProcessSettings&>(Settings), Weight);
}

void UTerScreenEffectPostProcess::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
	OutCurves.Add(WeightCurve);
}

void UTerScreenEffectPostProcessMaterial::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
	OutCurves.Add(WeightCurve);
	for (const FTerScreenEffectScalarParameter& Parameter : Parameters)
	{
		OutCurves.Add(Parameter.Curve);
	}
}

void UTerScreenEffectPostProcessMaterial::Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const
{
	if (Context.Runtime)
	{
		Context.Runtime->ApplyPostProcessMaterial(*this, Context, State);
	}
}

void UTerScreenEffectPostProcessMaterial::GetMaterials(TArray<UMaterialInterface*>& OutMaterials) const
{
	if (Material)
	{
		OutMaterials.AddUnique(Material);
	}
}
