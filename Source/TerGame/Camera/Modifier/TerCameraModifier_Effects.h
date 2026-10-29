#pragma once

#include "Camera/CameraModifier.h"
#include "Camera/Effect/TerCameraEffect.h"
#include "Camera/TerCameraMessages.h"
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
	/** Offset effects fade out over their StopBlendTime; FOV and zoom effects stop at once. */
	void StopEffect(FGameplayTag EffectTag);
	void StopJustDodgeEffect();
	void ClearEffects();
	void SetCinematicBlocked(bool bBlocked);
	void PlayDistortion(UMaterialInterface* Material, float Duration, float Strength,
		UCurveFloat* StrengthCurve, FName StrengthParameterName);
	void PlayScreenNoise(UObject* Source, const FTerCameraScreenNoiseSettings& Settings);
	void StopScreenNoise(UObject* Source = nullptr);
	void PlayChromaticAberration(float Duration, float Intensity, UCurveFloat* IntensityCurve);

	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

private:
	friend class FTerScreenNoiseTest;
	void UpdateScreenNoise();
	UPROPERTY(Transient)
	FTerCameraScreenNoiseSettings ScreenNoiseSettings;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ScreenNoiseMID;
	TWeakObjectPtr<UObject> ScreenNoiseSource;
	double ScreenNoiseStartedAt = 0.0;
	void UpdateJustDodge();
	bool PlayOffset(FGameplayTag EffectTag, const FTerCameraOffsetEffect& Effect);
	void BeginOffsetStop();
	void ResetOffset();
	void ApplyOffset(float DeltaTime, FMinimalViewInfo& InOutPOV, TConstArrayView<const AActor*> IgnoredActors);
	FVector ComputeOffsetTarget(const FTerCameraOffsetEffect& Effect, const FMinimalViewInfo& POV) const;
	bool PlayAlign(FGameplayTag EffectTag, const FTerCameraAlignEffect& Effect);
	void ResetAlign();
	void ApplyAlign(float DeltaTime);
	void SetLookInputBlocked(bool bBlocked);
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

	// --- Single offset slot. Deltas are kept in view space so blends follow the camera rotation.
	FGameplayTag OffsetTag;
	float OffsetElapsed = 0.0f;
	float OffsetDuration = 0.0f;
	FVector OffsetFromLocalDelta = FVector::ZeroVector;
	FVector OffsetLastLocalDelta = FVector::ZeroVector;
	bool bOffsetStopping = false;
	float OffsetStopElapsed = 0.0f;
	FVector OffsetStopLocalDelta = FVector::ZeroVector;
	float OffsetSuppressionWeight = 1.0f;

	// --- Single align slot. The look-input block is owned here and always released by ResetAlign.
	FGameplayTag AlignTag;
	float AlignElapsed = 0.0f;
	float AlignDuration = 0.0f;
	float AlignProgress = 0.0f;
	bool bLookInputBlocked = false;
};
