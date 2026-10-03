#pragma once

#include "Camera/TerCameraComponent.h"
#include "Components/ActorComponent.h"
#include "TerCombatComponent.generated.h"

class APlayerController;
class UTerCameraMode;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerLockOnTargetChangedSignature, AActor*, NewTarget);

/**
 * Player combat state owner. Currently holds only lock-on: target selection, switching,
 * automatic release, and the lock-on camera request.
 */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerCombatComponent();

	UFUNCTION(BlueprintCallable, Category="Combat|LockOn")
	void ToggleLockOn();

	/** Locks on to the best visible candidate. Returns false if none was found. */
	UFUNCTION(BlueprintCallable, Category="Combat|LockOn")
	bool StartLockOn();

	UFUNCTION(BlueprintCallable, Category="Combat|LockOn")
	void EndLockOn();

	UFUNCTION(BlueprintPure, Category="Combat|LockOn")
	bool IsLockedOn() const { return LockOnTarget.IsValid(); }

	UFUNCTION(BlueprintPure, Category="Combat|LockOn")
	AActor* GetLockOnTarget() const { return LockOnTarget.Get(); }

	/** World location the camera aims at on the current target. */
	bool GetLockOnTargetLocation(FVector& OutLocation) const;

	/**
	 * Switches to the closest visible candidate in the given screen direction (+X right, +Y down).
	 * Keeps the current target and returns false if there is none.
	 */
	bool RequestSwitchLockOnTarget(const FVector2D& ScreenDirection);

	UPROPERTY(BlueprintAssignable, Category="Combat|LockOn")
	FTerLockOnTargetChangedSignature OnLockOnTargetChanged;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Whether an actor can be locked on. Every pawn except the owner for now; a lock-on interface can replace this. */
	virtual bool IsLockOnCandidate(const AActor* Actor) const;

	FVector GetTargetPoint(const AActor* Actor) const;

	/** Camera mode requested while locked on. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn")
	TSubclassOf<UTerCameraMode> LockOnCameraModeClass;

	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn")
	int32 LockOnCameraPriority = 100;

	/** Maximum distance to acquire or switch to a target. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="0.0", Units="cm"))
	float SearchRadius = 1500.0f;

	/** Lock-on is released when the target is farther than this. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="0.0", Units="cm"))
	float BreakDistance = 2000.0f;

	/** Lock-on is released after the target stays off screen this long. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="0.0", Units="s"))
	float OffScreenReleaseTime = 0.5f;

	/** Screen border (fraction of the viewport) treated as off screen when acquiring a target. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="0.0", ClampMax="0.45"))
	float AcquireScreenMargin = 0.05f;

	/** Aim height on a character target as a fraction of the capsule half height above its center. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="-1.0", ClampMax="1.0"))
	float TargetHeightRatio = 0.6f;

	/** Candidates farther than this angle from the requested switch direction are ignored. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="0.0", ClampMax="90.0", Units="deg"))
	float SwitchMaxAngle = 60.0f;

private:
	APlayerController* GetOwningPlayerController() const;
	bool ProjectToScreen(const FVector& WorldLocation, FVector2D& OutScreenPosition, FVector2D& OutViewportSize) const;
	AActor* FindBestTarget() const;
	void SetLockOnTarget(AActor* NewTarget);

	TWeakObjectPtr<AActor> LockOnTarget;
	FTerCameraRequestHandle LockOnCameraRequest;
	float OffScreenTime = 0.0f;
};
