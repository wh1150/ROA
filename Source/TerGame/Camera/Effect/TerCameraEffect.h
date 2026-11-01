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
class UTerCharacterMovementProfile;
class UTerScreenEffectLibrary;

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

UENUM(BlueprintType)
enum class ETerCameraOffsetMode : uint8
{
	/** Moves the current camera by Offset in view space. */
	Additive,
	/** Places the camera from the owner's pivot with its own shoulder values, keeping the current view rotation. */
	Absolute,
};

/** Camera location effect. Only one offset applies at a time; a new one blends from the currently applied offset. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraOffsetEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset")
	ETerCameraOffsetMode Mode = ETerCameraOffsetMode::Additive;

	/** View-space move: X forward, Y right, Z up. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(EditCondition="Mode==ETerCameraOffsetMode::Additive", EditConditionHides, Units="cm"))
	FVector Offset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(EditCondition="Mode==ETerCameraOffsetMode::Absolute", EditConditionHides, ClampMin="0.0", Units="cm"))
	float ArmLength = 300.0f;

	/** Added to the owner's eye-height pivot, like the shoulder profile value. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(EditCondition="Mode==ETerCameraOffsetMode::Absolute", EditConditionHides, Units="cm"))
	float PivotHeightOffset = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(EditCondition="Mode==ETerCameraOffsetMode::Absolute", EditConditionHides, Units="cm"))
	float CameraRightOffset = 50.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(EditCondition="Mode==ETerCameraOffsetMode::Absolute", EditConditionHides, Units="cm"))
	float CameraUpOffset = 10.0f;

	/** Multiplies ArmLength by the player's wheel zoom. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(EditCondition="Mode==ETerCameraOffsetMode::Absolute", EditConditionHides))
	bool bApplyUserZoom = false;

	/** Weight over time, expected 0..1 (0 = current camera, 1 = full offset). Empty holds full weight for Duration. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset")
	TObjectPtr<UCurveFloat> Curve = nullptr;

	/** Zero derives the duration from the curve range. Reaching the end fades out over StopBlendTime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(ClampMin="0.0", Units="s"))
	float Duration = 0.0f;

	/** Blend from the previously applied offset when this one starts, and the fade when a higher camera request suppresses it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(ClampMin="0.0", Units="s"))
	float BlendTime = 0.2f;

	/** Fade back to the plain camera on a stop message or when the duration ends. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(ClampMin="0.0", Units="s"))
	float StopBlendTime = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Offset", meta=(ClampMin="0.0"))
	float CollisionSweepRadius = 12.0f;
};

UENUM(BlueprintType)
enum class ETerCameraAlignYaw : uint8
{
	/** The owner's facing direction plus YawOffset. */
	OwnerForward,
	/** Keeps the current yaw; only the pitch is aligned. */
	KeepCurrent,
};

/** Turns the player's view (control rotation) toward a direction. Only one align applies at a time.
 * Skipped while locked on, because the lock-on camera already aims at the target. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraAlignEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align")
	ETerCameraAlignYaw YawSource = ETerCameraAlignYaw::OwnerForward;

	/** Added to the owner's facing yaw. 0 looks where the character faces, 180 looks back at it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align", meta=(EditCondition="YawSource==ETerCameraAlignYaw::OwnerForward", EditConditionHides, Units="deg"))
	float YawOffset = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align")
	bool bAlignPitch = true;

	/** Target pitch. Negative looks down. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align", meta=(EditCondition="bAlignPitch", Units="deg", ClampMin="-89.0", ClampMax="89.0"))
	float Pitch = -10.0f;

	/** Progress toward the target over time, expected 0..1. Reaching 1 faces the target exactly. Empty turns at a constant rate over Duration. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align")
	TObjectPtr<UCurveFloat> Curve = nullptr;

	/** Zero derives the duration from the curve range. Look input is blocked until the end or a stop message. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align", meta=(ClampMin="0.0", Units="s"))
	float Duration = 0.0f;

	/** Ignores mouse/stick look input while playing. Off lets the player turn against the align. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Align")
	bool bBlockLookInput = true;
};

// --- 몽타주 Notify가 공유하는 화면 왜곡 설정. 시간은 슬로모션과 무관한 실제 초다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraDistortionSettings
{
	GENERATED_BODY()

	// --- 공통 Post Process 머티리얼. 카메라 시작 시 비동기 선로딩하며 비어 있으면 왜곡을 생략한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Distortion")
	TSoftObjectPtr<UMaterialInterface> Material = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/Ter/Camera/Materials/M_AttackDistortion.M_AttackDistortion")));

	// --- 왜곡 재생 시간(실제 초).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Distortion", meta=(ClampMin="0.01", Units="s"))
	float Duration = 0.5f;

	// --- 커브 출력에 곱할 왜곡 강도.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Distortion", meta=(ClampMin="0"))
	float Strength = 1.0f;

	// --- X=진행도 0~1, Y=강도 배율. 비어 있으면 일정한 강도를 사용한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Distortion")
	TObjectPtr<UCurveFloat> StrengthCurve;

	// --- 머티리얼에 전달할 강도 Scalar Parameter 이름.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Distortion")
	FName StrengthParameterName = TEXT("DistortionStrength");

	// --- 왜곡과 함께 카메라 색수차를 실행한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Chromatic Aberration")
	bool bEnableChromaticAberration = true;

	// --- 색수차 최대 강도(0~5).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Chromatic Aberration",
		meta=(EditCondition="bEnableChromaticAberration", EditConditionHides, ClampMin="0", ClampMax="5"))
	float ChromaticAberrationIntensity = 1.0f;

	// --- 색수차 재생 시간(실제 초). 왜곡 시간과 독립적이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Chromatic Aberration",
		meta=(EditCondition="bEnableChromaticAberration", EditConditionHides, ClampMin="0.01", Units="s"))
	float ChromaticAberrationDuration = 0.75f;

	// --- X=진행도 0~1, Y=색수차 강도 배율. 비어 있으면 일정한 강도를 사용한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Chromatic Aberration",
		meta=(EditCondition="bEnableChromaticAberration", EditConditionHides))
	TObjectPtr<UCurveFloat> ChromaticAberrationCurve;
};

/** Project camera-effect catalog. Effect kind is defined by the tag hierarchy. */
UCLASS(BlueprintType, Const)
class TERGAME_API UTerCameraEffectSet : public UDataAsset
{
	GENERATED_BODY()

public:
	// --- 모든 Ter Camera Distortion Notify가 사용하는 공통 설정. 개별 Notify에는 값을 저장하지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effects")
	FTerCameraDistortionSettings Distortion;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effects", meta=(Categories="Ter.Camera.Effect.FOV"))
	TMap<FGameplayTag, FTerCameraFieldOfViewEffect> FieldOfViewEffects;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effects", meta=(Categories="Ter.Camera.Effect.Zoom"))
	TMap<FGameplayTag, FTerCameraEmphasisZoomEffect> ZoomEffects;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effects", meta=(Categories="Ter.Camera.Effect.Shake"))
	TMap<FGameplayTag, FTerCameraShakeEffect> ShakeEffects;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effects", meta=(Categories="Ter.Camera.Effect.Offset"))
	TMap<FGameplayTag, FTerCameraOffsetEffect> OffsetEffects;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Effects", meta=(Categories="Ter.Camera.Effect.Align"))
	TMap<FGameplayTag, FTerCameraAlignEffect> AlignEffects;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FieldOfView", meta=(ClampMin="0.001"))
	float MinimumFieldOfView = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FieldOfView", meta=(ClampMin="0.001"))
	float MaximumFieldOfView = 170.0f;

	const FTerCameraFieldOfViewEffect* FindFieldOfViewEffect(FGameplayTag EffectTag) const;
	const FTerCameraEmphasisZoomEffect* FindZoomEffect(FGameplayTag EffectTag) const;
	const FTerCameraShakeEffect* FindShakeEffect(FGameplayTag EffectTag) const;
	const FTerCameraOffsetEffect* FindOffsetEffect(FGameplayTag EffectTag) const;
	const FTerCameraAlignEffect* FindAlignEffect(FGameplayTag EffectTag) const;
	float ResolveDuration(const FTerCameraFieldOfViewEffect& Effect) const;
	float ResolveDuration(const FTerCameraEmphasisZoomEffect& Effect) const;
	float ResolveDuration(const FTerCameraOffsetEffect& Effect) const;
	float ResolveDuration(const FTerCameraAlignEffect& Effect) const;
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
	UTerCameraSettings();

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	/** Highest to lowest. Only exact kinds in this list can request a mode. */
	UPROPERTY(Config, EditAnywhere, Category="Requests", meta=(Categories="Ter.Camera.Request"))
	TArray<FGameplayTag> RequestKindOrder;

	/** Highest to lowest. Only the first active state is looked up in the selected mode. */
	UPROPERTY(Config, EditAnywhere, Category="Requests", meta=(Categories="Ter.Camera.Profile"))
	TArray<FGameplayTag> StateOrder;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, Category="Effects")
	TSoftObjectPtr<UTerCameraEffectSet> EffectSet;

	UPROPERTY(Config, EditAnywhere, Category="Screen Effects")
	TSoftObjectPtr<UTerScreenEffectLibrary> ScreenEffectLibrary;

	/** Profile to preload with the Experience. Runtime effects use the instigator's own movement profile. */
	UPROPERTY(Config, EditAnywhere, Category="Preloading")
	TSoftObjectPtr<UTerCharacterMovementProfile> PreloadMovementProfile;

	/** Client camera resources held by the Experience's async loading handle. */
	void GetPreloadAssetPaths(TArray<FSoftObjectPath>& OutPaths) const;
};

/** Actor- and world-free lifetime/state core used by the camera effect modifier. */
class TERGAME_API FTerCameraEffectRuntime
{
public:
	bool Play(FGameplayTag EffectTag, float Duration);
	void Stop(FGameplayTag EffectTag);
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
