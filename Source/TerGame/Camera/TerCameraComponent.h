#pragma once

#include "Camera/CameraComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "Misc/Optional.h"
#include "TerCameraComponent.generated.h"

class APlayerController;
class UCanvas;
class UCurveFloat;
class UTerCameraMode;
class UTerCameraModeStack;
struct FTerCameraPushRequestMessage;
struct FTerCameraRemoveRequestMessage;
struct FTerCameraSetRequestProfileMessage;

/** Handle returned by UTerCameraComponent::PushCameraRequest. */
USTRUCT(BlueprintType)
struct FTerCameraRequestHandle
{
	GENERATED_BODY()

	bool IsValid() const { return Id != INDEX_NONE; }
	int32 GetId() const { return Id; }
	void Reset() { Id = INDEX_NONE; }

	UPROPERTY()
	int32 Id = INDEX_NONE;
};

/** A mode request ranked by its kind in the settings order list. Ties go to the newest request. */
USTRUCT()
struct FTerCameraRequest
{
	GENERATED_BODY()

	UPROPERTY()
	TSubclassOf<UTerCameraMode> ModeClass;

	UPROPERTY()
	FGameplayTag ProfileTag;

	UPROPERTY()
	FGameplayTag RequestKind;

	UPROPERTY()
	int32 Id = INDEX_NONE;

	/** External requests are automatically removed when this weak producer becomes invalid. */
	UPROPERTY()
	TWeakObjectPtr<UObject> Requester;

	UPROPERTY()
	TWeakObjectPtr<AActor> TargetActor;

	UPROPERTY()
	TWeakObjectPtr<AActor> AnchorActor;

	UPROPERTY()
	bool bRequesterBound = false;

	/** Development diagnostic latch; profile changes do not rearm the same request. */
	mutable bool bMissingProfileWarned = false;
};

/**
 * Player camera built on a weighted camera mode stack (ported from Lyra's ULyraCameraComponent).
 *
 * Instead of Lyra's per-frame delegate, the active mode is chosen by request kinds ranked in the
 * settings order list (combat, lock-on, volumes or presentation). With no request, the default
 * mode and profile are used. Character situation policy belongs to ATerCharacter; this component
 * stores requests/states and executes their selected view. The blended view also drives control rotation.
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

	/** Adds a request. A null ModeClass uses the default camera mode.
	 * AnchorActor: Focus reads GetActorEyesViewPoint (Pawn: eye height + control rotation). */
	UFUNCTION(BlueprintCallable, Category="Ter|Camera", meta=(AdvancedDisplay="TargetActor,AnchorActor"))
	FTerCameraRequestHandle PushCameraRequest(
		TSubclassOf<UTerCameraMode> ModeClass,
		UPARAM(meta=(Categories="Ter.Camera.Request")) FGameplayTag RequestKind,
		UPARAM(meta=(Categories="Ter.Camera.Profile")) FGameplayTag ProfileTag = FGameplayTag(),
		AActor* TargetActor = nullptr,
		AActor* AnchorActor = nullptr);

	/** Removes a request and resets the handle. */
	UFUNCTION(BlueprintCallable, Category="Ter|Camera")
	void RemoveCameraRequest(UPARAM(ref) FTerCameraRequestHandle& Handle);

	/** Updates only the profile; request id, kind, and target context are preserved. */
	UFUNCTION(BlueprintCallable, Category="Ter|Camera")
	bool SetCameraRequestProfile(
		FTerCameraRequestHandle Handle,
		UPARAM(meta=(Categories="Ter.Camera.Profile")) FGameplayTag ProfileTag);

	/** Invokes the delegate once after a completed view. Replacing or removing the request cancels it. */
	bool SetCameraRequestProfile(
		FTerCameraRequestHandle Handle,
		FGameplayTag ProfileTag,
		FSimpleDelegate OnPresentationComplete);

	UFUNCTION(BlueprintPure, Category="Ter|Camera")
	bool IsCameraRequestWinning(FTerCameraRequestHandle Handle) const;

	/** Selected profile of the winning handle, including state overrides. Empty means DefaultProfile
	 * or a nonwinning/removed handle. Reports the blend destination, not intermediate numeric values. */
	UFUNCTION(BlueprintPure, Category="Ter|Camera")
	FGameplayTag GetAppliedCameraRequestProfile(FTerCameraRequestHandle Handle) const;

	/** Activates a profile state for one producer without requesting a mode. Producers release independently. */
	UFUNCTION(BlueprintCallable, Category="Ter|Camera")
	bool SetCameraStateActive(
		UObject* Source,
		UPARAM(meta=(Categories="Ter.Camera.Profile")) FGameplayTag StateTag,
		bool bActive);

	/** World-independent selection. Order lists run from highest to lowest; unlisted kinds cannot win. */
	static const FTerCameraRequest* SelectWinningRequest(
		TConstArrayView<FTerCameraRequest> Requests,
		TConstArrayView<FGameplayTag> RequestOrder,
		TSubclassOf<UTerCameraMode> ModeClass = nullptr);
	static FGameplayTag SelectHighestPriorityState(
		const FGameplayTagContainer& States,
		TConstArrayView<FGameplayTag> StateOrder);

	TSubclassOf<UTerCameraMode> GetDefaultCameraModeClass() const { return DefaultCameraModeClass; }
	float GetFieldOfViewWithoutSpeedOffset() const;

	/** Change since our last actual controller write; includes look input and other external rotation writers. */
	FRotator GetExternalControlRotationDelta() const { return ExternalControlRotationDelta; }
	const UTerCameraModeStack* GetCameraModeStack() const { return CameraModeStack.Get(); }

	/** Returns the pivot when this frame's top mode opts into hiding occluding meshes. */
	bool TryGetOcclusionPivot(FVector& OutPivotLocation) const;

	/** Moves the wheel zoom one step in the sign of Direction; positive is farther. Ignored while the top
	 * camera mode does not use zoom or a cinematic owns the view target. Returns true when the step changed. */
	bool StepZoom(int32 Direction);
	/** Drop location/collision/view blending accumulated at the previous player position. */
	void ResetAfterTeleport();
	/** Rebase world-space view and interpolation state without restarting camera blending. */
	void ApplySpatialTransition(const FTransform& Transform);

	int32 GetZoomStep() const { return ZoomStep; }

	/** Smoothed arm length multiplier read by modes that use zoom. */
	float GetZoomArmLengthMultiplier() const { return ZoomArmLengthMultiplier; }

	/** Looks up the highest active state in the queried mode's table, including modes blending out.
	 * If unsupported, uses that mode's request profile or DefaultProfile; never tries a lower state. */
	FGameplayTag GetProfileTagForMode(TSubclassOf<UTerCameraMode> ModeClass) const;

	/** Whether the winning mode declares support for this exact effect kind. */
	bool AcceptsCameraEffect(FGameplayTag EffectType) const;

	/** Winning request context for a mode. The returned pointer is valid only within the current call scope and must not be cached. */
	const FTerCameraRequest* GetWinningRequestForMode(TSubclassOf<UTerCameraMode> ModeClass) const;

	void DrawDebug(UCanvas* Canvas) const;

protected:
	virtual void OnRegister() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView) override;

	/** Mode used when no request is active or a producer requests a null mode class. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera")
	TSubclassOf<UTerCameraMode> DefaultCameraModeClass;

	/** Maps horizontal owner speed (cm/s) to a field of view offset (degrees), applied after mode blending. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera|Speed")
	TObjectPtr<const UCurveFloat> SpeedFieldOfViewCurve;

	/** Smoothing for the speed field of view offset. Zero applies the curve value directly. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera|Speed", meta=(ClampMin="0.0"))
	float SpeedFieldOfViewInterpSpeed = 6.0f;

	/** Arm length multiplier per wheel zoom step, ordered from closest to farthest. Empty disables zoom.
	 * The step lasts for the session and is never saved. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera|Zoom", meta=(ClampMin="0.1"))
	TArray<float> ZoomArmLengthMultipliers;

	/** Step index used when play begins. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera|Zoom", meta=(ClampMin="0"))
	int32 DefaultZoomStep = 1;

	/** Smoothing toward the selected step's multiplier. Zero snaps. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera|Zoom", meta=(ClampMin="0.0"))
	float ZoomInterpSpeed = 10.0f;

private:
	TSubclassOf<UTerCameraMode> NormalizeModeClass(TSubclassOf<UTerCameraMode> ModeClass) const;
	FTerCameraRequestHandle AddCameraRequest(
		TSubclassOf<UTerCameraMode> ModeClass,
		FGameplayTag ProfileTag,
		FGameplayTag RequestKind,
		UObject* Requester,
		AActor* TargetActor,
		AActor* AnchorActor);
	bool IsExternalRequestKey(const FTerCameraRequest& Request, UObject* Requester, TSubclassOf<UTerCameraMode> NormalizedModeClass) const;
	FTerCameraRequest* FindExternalRequest(UObject* Requester, TSubclassOf<UTerCameraMode> ModeClass);
	void PruneInvalidRequesterRequests();
	const FTerCameraRequest* FindTopRequest() const;
	bool ValidateRequestKind(FGameplayTag RequestKind) const;
	const UTerCameraMode* FindModeForProfileQuery(TSubclassOf<UTerCameraMode> ModeClass) const;
	FGameplayTag GetSelectedProfileTag(TSubclassOf<UTerCameraMode> ModeClass) const;
	void PruneInvalidStateSources();
	void RebuildActiveStates();
	bool UpdateCameraModes(APlayerController* PlayerController = nullptr);
	void NotifyProfilePresentationComplete();
	float UpdateSpeedFieldOfViewOffset(float DeltaTime);
	float GetTargetZoomArmLengthMultiplier() const;
	void UpdateZoom(float DeltaTime);

	void OnPushRequestMessage(FGameplayTag Channel, const FTerCameraPushRequestMessage& Message);
	void OnRemoveRequestMessage(FGameplayTag Channel, const FTerCameraRemoveRequestMessage& Message);
	void OnSetRequestProfileMessage(FGameplayTag Channel, const FTerCameraSetRequestProfileMessage& Message);

	UPROPERTY(Transient)
	TObjectPtr<UTerCameraModeStack> CameraModeStack;

	uint64 LastModeEvaluationFrame = MAX_uint64;

	UPROPERTY(Transient)
	TArray<FTerCameraRequest> CameraRequests;

	int32 NextRequestId = 0;
	TMap<int32, FSimpleDelegate> ProfilePresentationCallbacks;

	struct FCameraStateSource
	{
		TWeakObjectPtr<UObject> Source;
		FGameplayTag StateTag;
	};

	TArray<FCameraStateSource> StateSources;
	FGameplayTagContainer ActiveStates;
	FGameplayMessageListenerHandle PushRequestListener;
	FGameplayMessageListenerHandle RemoveRequestListener;
	FGameplayMessageListenerHandle SetRequestProfileListener;

	TWeakObjectPtr<APlayerController> LastRotationController;
	TOptional<FRotator> LastFocusViewRotation;
	FRotator LastWrittenControlRotation = FRotator::ZeroRotator;
	FRotator ExternalControlRotationDelta = FRotator::ZeroRotator;

	float SpeedFieldOfViewOffset = 0.0f;

	int32 ZoomStep = INDEX_NONE;
	float ZoomArmLengthMultiplier = 1.0f;
};
