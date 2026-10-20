#pragma once

#include "Engine/DataAsset.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "UObject/SoftObjectPtr.h"
#include "TerCameraEffect.generated.h"

class FDataValidationContext;
class UCameraShakeBase;
class UCurveFloat;
class UMaterialInterface;

USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraFieldOfViewEffect
{
	GENERATED_BODY()

	/** Curve value multiplied by Strength and added to the final field of view. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FieldOfView")
	TObjectPtr<UCurveFloat> Curve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FieldOfView")
	float Strength = 1.0f;

	/** Zero derives the duration from the curve range. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FieldOfView", meta=(ClampMin="0.0"))
	float Duration = 0.0f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraEmphasisZoomEffect
{
	GENERATED_BODY()

	/** Positive moves forward along the input POV; negative moves backward. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom")
	float DollyDistance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom")
	TObjectPtr<UCurveFloat> DollyCurve = nullptr;

	/** Expected range is 0..1; values are clamped before applying MaxRotationAngle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom")
	TObjectPtr<UCurveFloat> RotationWeightCurve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom", meta=(ClampMin="0.0", ClampMax="180.0"))
	float MaxRotationAngle = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom", meta=(ClampMin="0.0"))
	float CollisionSweepRadius = 12.0f;

	/** Zero derives the duration from the longest curve range. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zoom", meta=(ClampMin="0.0"))
	float Duration = 0.0f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraShakeEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shake")
	TSubclassOf<UCameraShakeBase> ShakeClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shake", meta=(ClampMin="0.0"))
	float Scale = 1.0f;
};

/** Project camera-effect catalog. Effect kind is defined by the tag hierarchy. */
UCLASS(BlueprintType, Const)
class TERGAME_API UTerCameraEffectSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effects", meta=(Categories="Ter.Camera.Effect.FOV"))
	TMap<FGameplayTag, FTerCameraFieldOfViewEffect> FieldOfViewEffects;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effects", meta=(Categories="Ter.Camera.Effect.Zoom"))
	TMap<FGameplayTag, FTerCameraEmphasisZoomEffect> ZoomEffects;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effects", meta=(Categories="Ter.Camera.Effect.Shake"))
	TMap<FGameplayTag, FTerCameraShakeEffect> ShakeEffects;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FieldOfView", meta=(ClampMin="0.001"))
	float MinimumFieldOfView = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FieldOfView", meta=(ClampMin="0.001"))
	float MaximumFieldOfView = 170.0f;

	const FTerCameraFieldOfViewEffect* FindFieldOfViewEffect(FGameplayTag EffectTag) const;
	const FTerCameraEmphasisZoomEffect* FindZoomEffect(FGameplayTag EffectTag) const;
	const FTerCameraShakeEffect* FindShakeEffect(FGameplayTag EffectTag) const;
	float ResolveDuration(const FTerCameraFieldOfViewEffect& Effect) const;
	float ResolveDuration(const FTerCameraEmphasisZoomEffect& Effect) const;
	static float EvaluateCurve(const UCurveFloat* Curve, float ElapsedTime, float Duration);

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

/** Project-wide reference to the single camera-effect catalog. */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Ter Camera"))
class TERGAME_API UTerCameraSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, Category="Effects")
	TSoftObjectPtr<UTerCameraEffectSet> EffectSet;

	/** Camera-only overlay played alongside the successful dodge FOV effect. */
	UPROPERTY(Config, EditAnywhere, Category="Just Dodge")
	TSoftObjectPtr<UMaterialInterface> JustDodgeMaterial;

	/** X: normalized reward time (0-1). Y: overlay strength (0-1). End at zero for a smooth fade-out. */
	UPROPERTY(Config, EditAnywhere, Category="Just Dodge")
	TSoftObjectPtr<UCurveFloat> JustDodgeStrengthCurve;

	/** Client camera resources held by the Experience's async loading handle. */
	void GetPreloadAssetPaths(TArray<FSoftObjectPath>& OutPaths) const;
};

/** Actor- and world-free lifetime/state core used by the camera effect modifier. */
class TERGAME_API FTerCameraEffectRuntime
{
public:
	bool Play(FGameplayTag EffectTag, float Duration);
	void Advance(float DeltaTime);
	void Clear();
	void SetBlocked(bool bInBlocked);
	bool IsBlocked() const { return bBlocked; }
	bool IsActive(FGameplayTag EffectTag) const;
	float GetElapsedTime(FGameplayTag EffectTag) const;
	void GetActiveTags(TArray<FGameplayTag>& OutEffectTags) const;

	static float ClampFieldOfView(float BaseFieldOfView, float TotalOffset, float Minimum, float Maximum);

private:
	struct FPlaybackState
	{
		float ElapsedTime = 0.0f;
		float Duration = 0.0f;
	};

	TMap<FGameplayTag, FPlaybackState> ActiveEffects;
	bool bBlocked = false;
};
