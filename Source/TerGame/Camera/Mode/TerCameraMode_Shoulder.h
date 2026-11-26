#pragma once

#include "Camera/Mode/TerCameraMode.h"
#include "GameplayTagContainer.h"
#include "TerCameraMode_Shoulder.generated.h"

/** Camera placement for one shoulder-view profile. */
USTRUCT(BlueprintType)
struct FTerShoulderCameraProfile
{
	GENERATED_BODY()

	/** Distance from the pivot opposite the view direction. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder", meta=(ClampMin="0.0", Units="cm"))
	float ArmLength = 300.0f;

	/** View-space offset to the right from the end of the camera arm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder", meta=(Units="cm"))
	float CameraRightOffset = 50.0f;

	/** View-space offset upward from the end of the camera arm. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder", meta=(Units="cm"))
	float CameraUpOffset = 10.0f;

	/** World-up offset applied to the lagged pivot. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder", meta=(Units="cm"))
	float PivotHeightOffset = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder", meta=(UIMin="5.0", UIMax="170", ClampMin="5.0", ClampMax="170.0"))
	float FieldOfView = TER_CAMERA_DEFAULT_FOV;

	/** Horizontal (world X/Y) pivot follow speed. Zero disables lag. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder", meta=(ClampMin="0.0"))
	float LocationLagSpeed = 12.0f;

	/** Vertical (world Z) pivot follow speed. Negative follows LocationLagSpeed; zero disables vertical lag. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder", meta=(ClampMin="-1.0"))
	float VerticalLocationLagSpeed = -1.0f;

	/** Time to blend into this profile from the previous profile of the same mode. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder", meta=(ClampMin="0.0", Units="s"))
	float BlendTime = 0.4f;

	static FTerShoulderCameraProfile Lerp(const FTerShoulderCameraProfile& A, const FTerShoulderCameraProfile& B, float Alpha);
};

/**
 * Third-person shoulder view. The active profile comes from the highest-priority camera
 * request for this mode class; profile changes blend inside the mode, mode changes blend in the stack.
 * Create a Blueprint subclass to author profiles.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerCameraMode_Shoulder : public UTerCameraMode
{
	GENERATED_BODY()

public:
	UTerCameraMode_Shoulder();

	virtual void OnActivation() override;
	virtual void ApplySpatialTransition(const FTransform& Transform) override;
	virtual bool HasProfile(FGameplayTag ProfileTag) const override;
	virtual bool UsesUserZoom() const override { return bApplyUserZoom; }

protected:
	virtual void UpdateView(float DeltaTime) override final;
	virtual bool IsProfilePresentationComplete(FGameplayTag ProfileTag) const override;

	/** Base arm length: the profile arm length, scaled by the wheel zoom step when bApplyUserZoom is set. */
	virtual float ComputeBaseArmLength(float DeltaTime);

	/** Orbit pivot; collision still starts at the lagged player pivot. */
	virtual FVector ComputeCameraPivotLocation(const FVector& PlayerPivot, float DeltaTime);

	/** Rotation the shoulder arm is built around. The base mode follows the control rotation.
	 * BaseArmLength is the result of the base distance stage, for rotation solvers that test camera placement. */
	virtual FRotator ComputeViewRotation(const FVector& PivotLocation, float BaseArmLength, float DeltaTime);

	/** Final arm length. Lock-on framing can extend this stage without changing control rotation. */
	virtual float ComputeFinalArmLength(
		const FVector& PivotLocation,
		const FRotator& ViewRotation,
		float BaseArmLength,
		float DeltaTime);

	FVector GetLaggedPivotLocation(float DeltaTime);
	void UpdateProfile(float DeltaTime);
	const FTerShoulderCameraProfile& ResolveProfile(const FGameplayTag& ProfileTag) const;

	/** Profile used when the request carries no tag or an unknown tag. */
	UPROPERTY(EditDefaultsOnly, Category="Shoulder")
	FTerShoulderCameraProfile DefaultProfile;

	/** Profiles selected by the camera request's profile tag (for example Ter.Camera.Profile.Combat). */
	UPROPERTY(EditDefaultsOnly, Category="Shoulder", meta=(Categories="Ter.Camera.Profile"))
	TMap<FGameplayTag, FTerShoulderCameraProfile> Profiles;

	/** Radius of the pivot-to-camera ECC_Camera sphere sweep. */
	UPROPERTY(EditDefaultsOnly, Category="Shoulder|Collision", meta=(ClampMin="0.1", Units="cm"))
	float CollisionSweepRadius = 12.0f;

	/** Speed used only while the camera recovers outward after an obstruction clears. Zero snaps. */
	UPROPERTY(EditDefaultsOnly, Category="Shoulder|Collision", meta=(ClampMin="0.0"))
	float CollisionRecoveryInterpSpeed = 6.67f;

	/** Scales the base arm length by the camera component's wheel zoom step. While a mode without zoom is on top, wheel zoom input is ignored. */
	UPROPERTY(EditDefaultsOnly, Category="Shoulder|Zoom")
	bool bApplyUserZoom = true;

	FTerShoulderCameraProfile CurrentProfile;

private:
	FTerShoulderCameraProfile BlendFromProfile;
	FGameplayTag ActiveProfileTag;
	float ProfileBlendAlpha = 1.0f;
	bool bProfileInitialized = false;

	FVector LaggedPivotLocation = FVector::ZeroVector;
};
