#pragma once

#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "Engine/Scene.h"
#include "TerScreenEffectPostProcess.generated.h"

class UMaterialInterface;

/** Only checked override fields participate in the cached PP blend. */
UCLASS(EditInlineNew)
class TERGAME_API UTerScreenEffectPostProcess : public UTerScreenEffectElement
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Post Process")
	FPostProcessSettings Settings;

	/** Missing curve means full weight. Time is normalized to the curve's key range. */
	UPROPERTY(EditAnywhere, Category="Post Process")
	TObjectPtr<UCurveFloat> WeightCurve;

	virtual void Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const override;

	virtual void GetCurves(TArray<const UCurveFloat*>& OutCurves) const override;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerScreenEffectScalarParameter
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Parameter")
	FName Name;

	UPROPERTY(EditAnywhere, Category="Parameter")
	TObjectPtr<UCurveFloat> Curve;
};

UCLASS(EditInlineNew)
class TERGAME_API UTerScreenEffectPostProcessMaterial : public UTerScreenEffectElement
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Post Process")
	TObjectPtr<UMaterialInterface> Material;

	UPROPERTY(EditAnywhere, Category="Post Process")
	TArray<FTerScreenEffectScalarParameter> Parameters;

	/** Optional vector parameter: focus UV in R/G, normalized within the camera view. */
	UPROPERTY(EditAnywhere, Category="Post Process")
	FName FocusParameterName = NAME_None;

	UPROPERTY(EditAnywhere, Category="Post Process")
	ETerScreenEffectFocusSource FocusSource = ETerScreenEffectFocusSource::BodyCenter;

	UPROPERTY(EditAnywhere, Category="Post Process")
	TObjectPtr<UCurveFloat> WeightCurve;

	virtual void Apply(FTerScreenEffectContext& Context, FTerScreenEffectState& State) const override;

	virtual void GetCurves(TArray<const UCurveFloat*>& OutCurves) const override;

	virtual void GetMaterials(TArray<UMaterialInterface*>& OutMaterials) const override;
};

namespace TerScreenEffectPostProcess
{
	/** World-free curve/weight decisions for runtime use and independent review. */
	TERGAME_API float SampleCurve(const UCurveFloat* Curve, float Progress, float DefaultValue);

	TERGAME_API float EvaluateWeight(const UCurveFloat* Curve, float Progress, float ElementWeight);
}
