#pragma once

#include "Camera/TerCameraCollision.h"
#include "GameplayTagContainer.h"
#include "Templates/SubclassOf.h"
#include "UObject/Object.h"
#include "TerCameraMode.generated.h"

class AActor;
class UCanvas;
class UTerCameraComponent;

#define TER_CAMERA_DEFAULT_FOV			(80.0f)
#define TER_CAMERA_DEFAULT_PITCH_MIN	(-89.0f)
#define TER_CAMERA_DEFAULT_PITCH_MAX	(89.0f)

/** Blend function used when a camera mode becomes the top of the stack. */
UENUM(BlueprintType)
enum class ETerCameraModeBlendFunction : uint8
{
	Linear,
	EaseIn,
	EaseOut,
	EaseInOut,

	COUNT UMETA(Hidden)
};

/** View produced by a camera mode, blended across the mode stack. */
struct FTerCameraModeView
{
	FTerCameraModeView();

	void Blend(const FTerCameraModeView& Other, float OtherWeight);
	void ApplySpatialTransition(const FTransform& Transform);

	FVector Location;
	FRotator Rotation;
	FRotator ControlRotation;
	float FieldOfView;
	/** Use the blended view yaw as the reference for movement input. */
	bool bUseViewYawForMovement = false;
	/** True while an anchored camera contributes and movement should hold its previous yaw until input is released. */
	bool bPreserveMovementReferenceYaw;
};

/**
 * Base camera mode (ported from Lyra's ULyraCameraMode).
 * Instances are created per class by UTerCameraModeStack and outered to the camera component.
 */
UCLASS(Abstract, NotBlueprintable)
class TERGAME_API UTerCameraMode : public UObject
{
	GENERATED_BODY()

public:
	UTerCameraMode();

	UTerCameraComponent* GetTerCameraComponent() const;

	virtual UWorld* GetWorld() const override;

	AActor* GetTargetActor() const;

	const FTerCameraModeView& GetCameraModeView() const { return View; }

	virtual void OnActivation();
	virtual void ResetAfterTeleport();
	virtual void ApplySpatialTransition(const FTransform& Transform);
	virtual void OnDeactivation() {}

	void UpdateCameraMode(float DeltaTime);

	float GetBlendTime() const { return BlendTime; }
	/** Negative keeps the next mode's authored blend time. */
	virtual float GetBlendOutTimeOverride() const { return -1.0f; }
	/** Curve the next mode uses while blending in over this one. False keeps the next mode's authored curve. */
	virtual bool GetBlendOutCurveOverride(ETerCameraModeBlendFunction& OutFunction, float& OutExponent) const { return false; }
	/** True when the player's wheel zoom scales this mode's distance. */
	virtual bool UsesUserZoom() const { return false; }
	float GetBlendWeight() const { return BlendWeight; }
	void SetBlendWeight(float Weight);

	virtual void DrawDebug(UCanvas* Canvas) const;
	virtual bool HasProfile(FGameplayTag ProfileTag) const;
	bool AcceptsEffectType(FGameplayTag EffectType) const;

protected:
	/** Hide environmental meshes between the camera and player while this mode is on top. */
	UPROPERTY(EditDefaultsOnly, Category="View")
	bool bHideOccludingMeshes = false;

	/** Exact effect kinds accepted by this mode; independent of request ordering. */
	UPROPERTY(EditDefaultsOnly, Category="Effects", meta=(Categories="Ter.Camera.EffectType"))
	FGameplayTagContainer AcceptedEffectTypes;

	virtual FVector GetPivotLocation() const;
	virtual FRotator GetPivotRotation() const;
	FVector ResolveCameraCollision(
		const FVector& SweepStart,
		const FVector& DesiredLocation,
		float DeltaTime,
		bool bCollisionEnabled,
		float SweepRadius,
		float RecoveryInterpSpeed,
		const AActor* AdditionalIgnoredActor = nullptr);

	virtual void UpdateView(float DeltaTime);
	virtual void UpdateBlending(float DeltaTime);
	virtual bool IsProfilePresentationComplete(FGameplayTag ProfileTag) const;

	FTerCameraModeView View;

	/** Horizontal field of view in degrees. Subclasses may override per frame. */
	UPROPERTY(EditDefaultsOnly, Category="View", meta=(UIMin="5.0", UIMax="170", ClampMin="5.0", ClampMax="170.0"))
	float FieldOfView;

	UPROPERTY(EditDefaultsOnly, Category="View", meta=(UIMin="-89.9", UIMax="89.9", ClampMin="-89.9", ClampMax="89.9"))
	float ViewPitchMin;

	UPROPERTY(EditDefaultsOnly, Category="View", meta=(UIMin="-89.9", UIMax="89.9", ClampMin="-89.9", ClampMax="89.9"))
	float ViewPitchMax;

	/** How long it takes to blend in this mode when it becomes the top of the stack. */
	UPROPERTY(EditDefaultsOnly, Category="Blending")
	float BlendTime;

	UPROPERTY(EditDefaultsOnly, Category="Blending")
	ETerCameraModeBlendFunction BlendFunction;

	UPROPERTY(EditDefaultsOnly, Category="Blending")
	float BlendExponent;

	float BlendAlpha;
	float BlendWeight;

	/** If true, skips interpolation for one update and snaps to the ideal view. */
	UPROPERTY(Transient)
	uint32 bResetInterpolation : 1;

	FTerCameraCollisionState CollisionState;

private:
	friend class UTerCameraComponent;
	friend class UTerCameraModeStack;
	friend class FTerExecutionRideShotTest;
	float TransitionBlendTimeOverride = -1.0f;
	/** Set on every push from the mode it blends in over (cleared when that mode gives none). */
	bool bTransitionCurveOverride = false;
	ETerCameraModeBlendFunction TransitionBlendFunction = ETerCameraModeBlendFunction::EaseInOut;
	float TransitionBlendExponent = 2.0f;
	ETerCameraModeBlendFunction GetEffectiveBlendFunction() const { return bTransitionCurveOverride ? TransitionBlendFunction : BlendFunction; }
	float GetEffectiveBlendExponent() const { return bTransitionCurveOverride ? TransitionBlendExponent : BlendExponent; }
};

/** Weighted stack of camera modes (ported from Lyra's ULyraCameraModeStack). */
UCLASS()
class TERGAME_API UTerCameraModeStack : public UObject
{
	GENERATED_BODY()

public:
	void PushCameraMode(TSubclassOf<UTerCameraMode> CameraModeClass);

	bool EvaluateStack(float DeltaTime, FTerCameraModeView& OutCameraModeView);
	void DeactivateAll();
	void ResetAfterTeleport();
	void ApplySpatialTransition(const FTransform& Transform);

	/** Returns the existing instance of the given mode class, or null if it was never pushed. */
	UTerCameraMode* FindCameraModeInstance(TSubclassOf<UTerCameraMode> CameraModeClass) const;
	bool IsTopCameraMode(const UTerCameraMode* Mode) const
	{
		return !CameraModeStack.IsEmpty() && CameraModeStack[0] == Mode;
	}

	void DrawDebug(UCanvas* Canvas) const;

private:
	friend class UTerCameraComponent;

	UTerCameraMode* GetCameraModeInstance(TSubclassOf<UTerCameraMode> CameraModeClass);

	void UpdateStack(float DeltaTime);
	void BlendStack(FTerCameraModeView& OutCameraModeView) const;

	UPROPERTY()
	TArray<TObjectPtr<UTerCameraMode>> CameraModeInstances;

	UPROPERTY()
	TArray<TObjectPtr<UTerCameraMode>> CameraModeStack;
};
