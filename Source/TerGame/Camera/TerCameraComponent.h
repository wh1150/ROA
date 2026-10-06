#pragma once

#include "Camera/CameraComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "TerCameraComponent.generated.h"

class UCanvas;
class UCurveFloat;
class UTerCameraMode;
class UTerCameraModeStack;
struct FTerCombatStateMessage;

/** Handle returned by UTerCameraComponent::PushCameraRequest. */
USTRUCT(BlueprintType)
struct FTerCameraRequestHandle
{
	GENERATED_BODY()

	bool IsValid() const { return Id != INDEX_NONE; }
	void Reset() { Id = INDEX_NONE; }

	UPROPERTY()
	int32 Id = INDEX_NONE;
};

/** A request for a camera mode and profile. The highest priority wins; ties go to the newest request. */
USTRUCT()
struct FTerCameraRequest
{
	GENERATED_BODY()

	UPROPERTY()
	TSubclassOf<UTerCameraMode> ModeClass;

	UPROPERTY()
	FGameplayTag ProfileTag;

	UPROPERTY()
	int32 Priority = 0;

	UPROPERTY()
	int32 Id = INDEX_NONE;
};

/**
 * Player camera built on a weighted camera mode stack (ported from Lyra's ULyraCameraComponent).
 *
 * Instead of Lyra's per-frame delegate, the active mode is chosen by prioritized requests from
 * gameplay (combat state, lock-on, and later volumes or cinematics). With no request, the default
 * mode and profile are used. The blended view also drives the controller's control rotation.
 */
UCLASS(ClassGroup=Camera, meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCameraComponent : public UCameraComponent
{
	GENERATED_BODY()

public:
	UTerCameraComponent(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintPure, Category="Ter|Camera")
	static UTerCameraComponent* FindCameraComponent(const AActor* Actor) { return Actor ? Actor->FindComponentByClass<UTerCameraComponent>() : nullptr; }

	/** The actor the camera follows. */
	virtual AActor* GetTargetActor() const { return GetOwner(); }

	/** Adds a request. A null ModeClass uses the default camera mode. */
	UFUNCTION(BlueprintCallable, Category="Ter|Camera")
	FTerCameraRequestHandle PushCameraRequest(TSubclassOf<UTerCameraMode> ModeClass, FGameplayTag ProfileTag, int32 Priority);

	/** Removes a request and resets the handle. */
	UFUNCTION(BlueprintCallable, Category="Ter|Camera")
	void RemoveCameraRequest(UPARAM(ref) FTerCameraRequestHandle& Handle);

	TSubclassOf<UTerCameraMode> GetDefaultCameraModeClass() const { return DefaultCameraModeClass; }

	/** Profile tag from the highest-priority request for the given mode class. */
	FGameplayTag GetProfileTagForMode(TSubclassOf<UTerCameraMode> ModeClass) const;

	/** Change in control rotation since the camera last wrote it, i.e. this frame's look input. */
	FRotator GetLookInputDelta() const { return LookInputDelta; }

	void DrawDebug(UCanvas* Canvas) const;

protected:
	virtual void OnRegister() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView) override;

	/** Mode used when no request is active, and by the combat profile request. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera")
	TSubclassOf<UTerCameraMode> DefaultCameraModeClass;

	/** Profile used by the default mode when no request names one. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera", meta=(Categories="Ter.Camera.Profile"))
	FGameplayTag DefaultProfileTag;

	/** Profile requested while the owner is in combat (TerPlayerTags::Message_CombatState). */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera", meta=(Categories="Ter.Camera.Profile"))
	FGameplayTag CombatProfileTag;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera")
	int32 CombatProfilePriority = 10;

	/** Maps horizontal owner speed (cm/s) to a field of view offset (degrees), applied after mode blending. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera|Speed")
	TObjectPtr<const UCurveFloat> SpeedFieldOfViewCurve;

	/** Smoothing for the speed field of view offset. Zero applies the curve value directly. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera|Speed", meta=(ClampMin="0.0"))
	float SpeedFieldOfViewInterpSpeed = 6.0f;

private:
	const FTerCameraRequest* FindTopRequest() const;
	void UpdateCameraModes();
	void UpdateLookInputDelta(const APlayerController* PlayerController);
	float UpdateSpeedFieldOfViewOffset(float DeltaTime);

	void OnCombatStateMessage(FGameplayTag Channel, const FTerCombatStateMessage& Message);

	UPROPERTY(Transient)
	TObjectPtr<UTerCameraModeStack> CameraModeStack;

	UPROPERTY(Transient)
	TArray<FTerCameraRequest> CameraRequests;

	int32 NextRequestId = 0;

	FTerCameraRequestHandle CombatProfileRequest;
	FGameplayMessageListenerHandle CombatStateListener;

	FRotator LookInputDelta = FRotator::ZeroRotator;
	FRotator LastControlRotation = FRotator::ZeroRotator;
	uint64 LastViewFrame = 0;

	float SpeedFieldOfViewOffset = 0.0f;
};
