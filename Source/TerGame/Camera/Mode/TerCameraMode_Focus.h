#pragma once

#include "Camera/Mode/TerCameraMode.h"
#include "GameplayTagContainer.h"
#include "Misc/Optional.h"
#include "TerCameraMode_Focus.generated.h"

class AActor;

UENUM(BlueprintType)
enum class ETerFocusPlacementRule : uint8
{
	Orbit,
	Anchor,
	/** Place the player between the focus point and the camera, keeping the entry distance and height. */
	PlayerRelative
};

UENUM(BlueprintType)
enum class ETerFocusRotationRule : uint8
{
	LookAtTarget,
	AnchorRotation
};

/** Selects how a Focus profile resolves the point that the camera orbits and looks at. */
UENUM(BlueprintType)
enum class ETerFocusPointSource : uint8
{
	LocalOffset,
	Socket
};

/** Focus point and camera placement settings for a Focus profile. */
USTRUCT(BlueprintType)
struct FTerFocusCameraProfile
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus")
	ETerFocusPlacementRule PlacementRule = ETerFocusPlacementRule::Orbit;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(EditCondition="PlacementRule == ETerFocusPlacementRule::Anchor", EditConditionHides))
	ETerFocusRotationRule RotationRule = ETerFocusRotationRule::LookAtTarget;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus")
	ETerFocusPointSource FocusPointSource = ETerFocusPointSource::LocalOffset;

	/** Socket on the target actor. Missing sockets fall back to TargetLocalOffset. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(EditCondition="FocusPointSource == ETerFocusPointSource::Socket", EditConditionHides))
	FName TargetSocketName;

	/** Target-local point used by LocalOffset and as the fallback for a missing socket. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(Units="cm"))
	FVector TargetLocalOffset = FVector::ZeroVector;

	/** Blends from the request target's focus point (0) to the camera owner's focus point (1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(ClampMin="0.0", ClampMax="1.0"))
	float OwnerFocusWeight = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(EditCondition="OwnerFocusWeight > 0.0", EditConditionHides))
	ETerFocusPointSource OwnerFocusPointSource = ETerFocusPointSource::LocalOffset;

	/** Missing owner sockets fall back to OwnerLocalOffset. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(EditCondition="OwnerFocusWeight > 0.0 && OwnerFocusPointSource == ETerFocusPointSource::Socket", EditConditionHides))
	FName OwnerSocketName = NAME_None;

	/** Owner-local point used by LocalOffset and as the fallback for a missing socket. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(EditCondition="OwnerFocusWeight > 0.0", EditConditionHides, Units="cm"))
	FVector OwnerLocalOffset = FVector::ZeroVector;

	/** Yaw of the target-to-camera orbit direction, relative to the target yaw captured for the request. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(EditCondition="PlacementRule == ETerFocusPlacementRule::Orbit", EditConditionHides, Units="deg"))
	float OrbitYaw = 180.0f;

	/** Pitch of the target-to-camera orbit direction. Positive values place the camera above the target. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(EditCondition="PlacementRule == ETerFocusPlacementRule::Orbit", EditConditionHides, UIMin="-89.9", UIMax="89.9", ClampMin="-89.9", ClampMax="89.9", Units="deg"))
	float OrbitPitch = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(EditCondition="PlacementRule == ETerFocusPlacementRule::Orbit", EditConditionHides, ClampMin="0.0", Units="cm"))
	float OrbitDistance = 300.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(UIMin="5.0", UIMax="170", ClampMin="5.0", ClampMax="170.0"))
	float FieldOfView = TER_CAMERA_DEFAULT_FOV;

	/** Time to blend into this profile from the previous profile of the same mode. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(ClampMin="0.0", Units="s"))
	float BlendTime = 0.4f;

	/** World-space socket follow speed. Zero disables lag. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus", meta=(EditCondition="FocusPointSource == ETerFocusPointSource::Socket", EditConditionHides, ClampMin="0.0"))
	float SocketLocationLagSpeed = 12.0f;

	/** Enables a focus-point-to-camera collision sweep for this profile. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus|Collision")
	bool bEnableCollision = false;

	static FTerFocusCameraProfile Lerp(const FTerFocusCameraProfile& A, const FTerFocusCameraProfile& B, float Alpha);
};

/**
 * Target-focused orbit camera. The winning request supplies only actor context; authored profiles
 * own all camera placement values. Profile changes blend inside the mode, while mode changes blend
 * through the camera stack.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerCameraMode_Focus : public UTerCameraMode
{
	GENERATED_BODY()

public:
	UTerCameraMode_Focus();

	virtual void OnActivation() override;
	virtual void ResetAfterTeleport() override;
	virtual void ApplySpatialTransition(const FTransform& Transform) override;
	virtual bool HasProfile(FGameplayTag ProfileTag) const override;

protected:
	virtual void UpdateView(float DeltaTime) override;
	virtual bool IsProfilePresentationComplete(FGameplayTag ProfileTag) const override;

	/** Profile used when the request carries no tag or an unknown tag. */
	UPROPERTY(EditDefaultsOnly, Category="Focus")
	FTerFocusCameraProfile DefaultProfile;

	/** Profiles selected by the winning camera request's profile tag. */
	UPROPERTY(EditDefaultsOnly, Category="Focus", meta=(Categories="Ter.Camera.Profile"))
	TMap<FGameplayTag, FTerFocusCameraProfile> Profiles;

	/** Radius of the focus-point-to-camera ECC_Camera sphere sweep. */
	UPROPERTY(EditDefaultsOnly, Category="Focus|Collision", meta=(ClampMin="0.1", Units="cm"))
	float CollisionSweepRadius = 12.0f;

	/** Speed used only while the camera recovers outward after an obstruction clears. Zero snaps. */
	UPROPERTY(EditDefaultsOnly, Category="Focus|Collision", meta=(ClampMin="0.0"))
	float CollisionRecoveryInterpSpeed = 6.67f;

private:
	enum class ERequestContextChange : uint8
	{
		None,
		Initialized,
		TargetChanged,
		AnchorChanged,
		RequestIdChanged
	};

	struct FRequestContext
	{
		int32 Id = INDEX_NONE;
		FGameplayTag ProfileTag;
		TWeakObjectPtr<AActor> TargetActor;
		TWeakObjectPtr<AActor> AnchorActor;
		bool bTargetWasProvided = false;
	};

	ERequestContextChange UpdateRequestContext();
	AActor* ResolveFocusTarget() const;
	FVector ResolveProfileFocusPoint(const FTerFocusCameraProfile& Profile, AActor* FocusTarget, float DeltaTime,
		FVector& OutTargetFocusPoint);
	FVector ResolveTargetFocusPoint(const FTerFocusCameraProfile& Profile, const AActor& FocusTarget, float DeltaTime);
	bool TryResolveSocketLocation(const AActor* FocusTarget, FName SocketName, FVector& OutLocation) const;
	const FTerFocusCameraProfile& ResolveProfile(const FGameplayTag& ProfileTag) const;
	void CaptureControlRotation();

	FRequestContext RequestContext;
	bool bRequestContextInitialized = false;
	float CapturedTargetYaw = 0.0f;
	FRotator CapturedControlRotation = FRotator::ZeroRotator;

	FTerFocusCameraProfile CurrentProfile;
	FTerFocusCameraProfile BlendFromProfile;
	FGameplayTag ActiveProfileTag;
	float ProfileBlendAlpha = 1.0f;
	bool bProfileInitialized = false;

	FVector CurrentFocusPoint = FVector::ZeroVector;
	FVector BlendFromFocusPoint = FVector::ZeroVector;
	bool bFocusPointInitialized = false;
	TOptional<FVector> PlayerRelativeOffset;

	FVector LaggedSocketWorldLocation = FVector::ZeroVector;
	bool bSocketLagInitialized = false;
	ETerFocusPlacementRule BlendFromPlacementRule = ETerFocusPlacementRule::Orbit;
	FVector BlendFromCameraLocation = FVector::ZeroVector;
	FRotator BlendFromCameraRotation = FRotator::ZeroRotator;
};
