#pragma once

#include "Camera/CameraModifier.h"
#include "Camera/Effect/TerCameraEffect.h"
#include "TerCameraModifier_Effects.generated.h"

class AActor;
class UMaterialInterface;
class UMaterialInstanceDynamic;

/** Applies all active non-shake gameplay camera effects once to the input POV. */
UCLASS(Blueprintable)
class TERGAME_API UTerCameraModifier_Effects : public UCameraModifier
{
	GENERATED_BODY()

public:
	UTerCameraModifier_Effects(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	void SetEffectSet(const UTerCameraEffectSet* InEffectSet);
	bool PlayEffect(FGameplayTag EffectTag, AActor* Instigator, float PostProcessDuration = 0.0f);
	void StopJustDodgeEffect();
	void ClearEffects();
	void SetCinematicBlocked(bool bBlocked);
	void PlayDistortion(UMaterialInterface* Material, float Duration, float Strength,
		UCurveFloat* StrengthCurve, FName StrengthParameterName);
	void PlayChromaticAberration(float Duration, float Intensity, UCurveFloat* IntensityCurve);

	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

private:
	void UpdateJustDodge();
	void UpdateDistortion();
	void UpdateChromaticAberration();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> JustDodgeMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> JustDodgeInstance;

	UPROPERTY(Transient)
	TObjectPtr<UCurveFloat> JustDodgeStrengthCurve;

	double JustDodgeStartTime = 0.0;
	float JustDodgeDuration = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<UCurveFloat> ChromaticAberrationCurve;

	double ChromaticAberrationStartTime = 0.0;
	float ChromaticAberrationDuration = 0.0f;
	float ChromaticAberrationIntensity = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DistortionMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UCurveFloat> DistortionStrengthCurve;

	double DistortionStartTime = 0.0;
	float DistortionDuration = 0.0f;
	float DistortionStrength = 0.0f;
	FName DistortionStrengthParameterName;

	UPROPERTY(Transient)
	TObjectPtr<const UTerCameraEffectSet> EffectSet;

	TMap<FGameplayTag, TWeakObjectPtr<AActor>> EffectInstigators;
	FTerCameraEffectRuntime Runtime;
};
