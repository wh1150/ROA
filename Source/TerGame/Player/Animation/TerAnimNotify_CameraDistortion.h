#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_CameraDistortion.generated.h"

class UCurveFloat;
class UMaterialInterface;

UCLASS(meta=(DisplayName="Ter Camera Distortion"))
class TERGAME_API UTerAnimNotify_CameraDistortion : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Distortion")
	TObjectPtr<UMaterialInterface> Material = nullptr;

	/** Real-time seconds, unaffected by slow motion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Distortion", meta=(ClampMin="0.01"))
	float Duration = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Distortion", meta=(ClampMin="0.0"))
	float Strength = 1.0f;

	/** X: normalized time 0..1. Y: strength multiplier. Unassigned uses a constant 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Distortion")
	TObjectPtr<UCurveFloat> StrengthCurve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Distortion")
	FName StrengthParameterName = TEXT("DistortionStrength");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chromatic Aberration")
	bool bEnableChromaticAberration = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chromatic Aberration",
		meta=(EditCondition="bEnableChromaticAberration", EditConditionHides, ClampMin="0.0", ClampMax="5.0"))
	float ChromaticAberrationIntensity = 1.0f;

	/** Real-time seconds, unaffected by slow motion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chromatic Aberration",
		meta=(EditCondition="bEnableChromaticAberration", EditConditionHides, ClampMin="0.01"))
	float ChromaticAberrationDuration = 0.2f;

	/** X: normalized time 0..1. Y: intensity multiplier. Unassigned uses a constant 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chromatic Aberration",
		meta=(EditCondition="bEnableChromaticAberration", EditConditionHides))
	TObjectPtr<UCurveFloat> ChromaticAberrationCurve = nullptr;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
