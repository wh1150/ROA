#pragma once

#include "Camera/TerCameraMode.h"
#include "GameplayTagContainer.h"
#include "TerCameraMode_Shoulder.generated.h"

/** Camera placement for one shoulder-view profile. Offsets follow USpringArmComponent conventions. */
USTRUCT(BlueprintType)
struct FTerShoulderCameraProfile
{
	GENERATED_BODY()

	/** Distance from the pivot back along the view direction. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder", meta=(ClampMin="0.0", Units="cm"))
	float ArmLength = 300.0f;

	/** Offset at the end of the arm in view space (Y = right shoulder, Z = up). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder")
	FVector SocketOffset = FVector(0.0f, 50.0f, 10.0f);

	/** Offset added to the pivot in world space. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder")
	FVector TargetOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder", meta=(UIMin="5.0", UIMax="170", ClampMin="5.0", ClampMax="170.0"))
	float FieldOfView = TER_CAMERA_DEFAULT_FOV;

	/** Pivot follow speed. Zero disables lag. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Shoulder", meta=(ClampMin="0.0"))
	float LocationLagSpeed = 12.0f;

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

protected:
	virtual void UpdateView(float DeltaTime) override;

	/** Rotation the shoulder arm is built around. The base mode follows the control rotation. */
	virtual FRotator ComputeViewRotation(const FVector& PivotLocation, float DeltaTime);

	FVector GetLaggedPivotLocation(float DeltaTime);
	void UpdateProfile(float DeltaTime);
	const FTerShoulderCameraProfile& ResolveProfile(const FGameplayTag& ProfileTag) const;

	/** Profile used when the request carries no tag or an unknown tag. */
	UPROPERTY(EditDefaultsOnly, Category="Shoulder")
	FTerShoulderCameraProfile DefaultProfile;

	/** Profiles selected by the camera request's profile tag (for example Ter.Camera.Profile.Combat). */
	UPROPERTY(EditDefaultsOnly, Category="Shoulder", meta=(Categories="Ter.Camera.Profile"))
	TMap<FGameplayTag, FTerShoulderCameraProfile> Profiles;

	FTerShoulderCameraProfile CurrentProfile;

private:
	FTerShoulderCameraProfile BlendFromProfile;
	FGameplayTag ActiveProfileTag;
	float ProfileBlendAlpha = 1.0f;
	bool bProfileInitialized = false;

	FVector LaggedPivotLocation = FVector::ZeroVector;
};
