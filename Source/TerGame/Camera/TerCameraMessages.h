#pragma once

#include "Camera/TerCameraPriority.h"
#include "GameplayTagContainer.h"
#include "TerCameraMessages.generated.h"

class AActor;
class UTerCameraMode;

/** Adds or updates the single external request identified by Requester + ModeClass. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraPushRequestMessage
{
	GENERATED_BODY()

	/** Owner of the camera component that should receive this local presentation request. */
	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> CameraOwner = nullptr;

	/** Actual producer instance whose lifetime owns the request (for example, a GA or volume). */
	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<UObject> Requester = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TSubclassOf<UTerCameraMode> ModeClass;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera", meta=(Categories="Ter.Camera.Profile"))
	FGameplayTag ProfileTag;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	ETerCameraRequestPriority Priority = ETerCameraRequestPriority::Exploration;

	/** Reserved for target-aware modes such as Focus. */
	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> TargetActor = nullptr;

	/** Reserved for anchored modes such as fixed cameras. Focus reads GetActorEyesViewPoint (Pawn: eye height + control rotation). */
	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> AnchorActor = nullptr;
};

/** Removes the external request identified by Requester + ModeClass. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraRemoveRequestMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> CameraOwner = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<UObject> Requester = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TSubclassOf<UTerCameraMode> ModeClass;
};

/** Changes only the profile of the external request identified by Requester + ModeClass. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraSetRequestProfileMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> CameraOwner = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<UObject> Requester = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TSubclassOf<UTerCameraMode> ModeClass;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera", meta=(Categories="Ter.Camera.Profile"))
	FGameplayTag ProfileTag;
};

/** Plays one named, data-driven camera effect from the actor that triggered it. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraPlayEffectMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> Instigator = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera", meta=(Categories="Ter.Camera.Effect"))
	FGameplayTag EffectTag;

	/** Real-time duration of the successful dodge overlay, including its curve-driven fade-out. */
	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera", meta=(ClampMin="0.0", Units="s"))
	float PostProcessDuration = 0.0f;
};

/** Stops one playing camera effect. Offset effects fade out over their StopBlendTime; other kinds stop at once. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerCameraStopEffectMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera")
	TObjectPtr<AActor> Instigator = nullptr;

	UPROPERTY(BlueprintReadWrite, Category="Ter|Camera", meta=(Categories="Ter.Camera.Effect"))
	FGameplayTag EffectTag;
};
