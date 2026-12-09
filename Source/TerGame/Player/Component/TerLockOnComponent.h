#pragma once

#include "Camera/TerCameraComponent.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "Components/ActorComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TimerManager.h"
#include "TerLockOnComponent.generated.h"

class AController;
class APawn;
class APlayerController;
class UEnhancedInputComponent;
class UInputAction;
class UTerCameraMode;
class UBossArmorComponent;
class UMeshComponent;
class UTerTargetInfoViewModel;
struct FTerLockOnEntryCompletedMessage;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerLockOnTargetChangedSignature, AActor*, NewTarget);

/**
 * Player lock-on state owner: target selection, switching,
 * automatic release, and the lock-on camera request.
 */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerLockOnComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerLockOnComponent();

	UFUNCTION(BlueprintCallable, Category="Combat|LockOn")
	void ToggleLockOn();

	/** Locks on to the best visible candidate. Returns false if none was found. */
	UFUNCTION(BlueprintCallable, Category="Combat|LockOn")
	bool StartLockOn();

	/** Acquire an explicitly aimed target using the normal eligibility and acquisition distance. */
	bool StartLockOnTarget(AActor* Target);

	UFUNCTION(BlueprintCallable, Category="Combat|LockOn")
	void EndLockOn();

	UFUNCTION(BlueprintPure, Category="Combat|LockOn")
	bool IsLockedOn() const { return LockOnTarget.IsValid(); }

	UFUNCTION(BlueprintPure, Category="Combat|LockOn")
	AActor* GetLockOnTarget() const { return LockOnTarget.Get(); }

	/** NAME_None denotes the default point, including fallback from an invalid authored point. */
	UFUNCTION(BlueprintPure, Category="Combat|LockOn")
	FName GetLockOnPointId() const;

	// --- 현재 대상의 최초 입장 연출이 완료됐는지 확인한다. 타겟 선택과 구분한다.
	UFUNCTION(BlueprintPure, Category="Combat|LockOn")
	bool IsLockOnComplete() const { return HasCompletedLockOnEntry(LockOnTarget.Get()); }

	// --- 이 오너가 해당 몬스터의 입장 연출을 끝낸 기록. 해제 후에도 유지한다.
	UFUNCTION(BlueprintPure, Category="Combat|LockOn")
	bool HasCompletedLockOnEntry(AActor* Target) const;

	// --- HUD의 Shrink 진입 알림. 현재 대상만 기록하며 중복/이전 대상 알림은 무시한다.
	void CompleteLockOnEntry(AActor* Target);

	// --- HUD 아머 연출과 화면 효과 동기화 -----------------------------
	void SetLockOnHighlightRemaining(AActor* Target, float Remaining);
	void StartArmorFocusHighlight(FName ArmorEntryId, float Duration);
	void FinishArmorFocusHighlight(FName ArmorEntryId);
	// --- 카메라 채널 재생 상태 조회 -----------------------------
	FName GetHighlightArmorEntry() const { return HighlightArmorEntry; }
	bool IsHighlightingEntry() const { return bHighlightingEntry; }
	float GetHighlightRemainingTime() const;
	float GetHighlightElapsedTime() const;
	bool IsArmorFocusHighlightActive(FName ArmorEntryId) const;

	UPROPERTY(BlueprintAssignable, Category="Combat|LockOn")
	FTerLockOnTargetChangedSignature OnLockOnCompleted;

	/** Selected point used by camera, movement facing, and attack facing. */
	bool GetLockOnTargetLocation(FVector& OutLocation) const;

	/** Reuses lock-on eligibility and aim point without acquiring or switching a target. */
	bool TryGetFramingTargetLocation(const AActor* Actor, FVector& OutLocation) const
	{
		if (!IsLockOnCandidate(Actor)) { return false; }
		if (Actor == LockOnTarget.Get()) { return GetLockOnTargetLocation(OutLocation); }
		OutLocation = GetTargetPoint(Actor);
		return true;
	}

	/**
	 * Switches to the closest visible candidate in the given screen direction (+X right, +Y down).
	 * Keeps the current target and returns false if there is none.
	 */
	bool RequestSwitchLockOnTarget(const FVector2D& ScreenDirection);

	/** Cycles the fixed lock-on list: +1 right, -1 left, wrapping at either end. */
	bool RequestCycleLockOnTarget(int32 Step);

	void InitializeLookInput(UEnhancedInputComponent* InputComponent,
		const UInputAction* MouseAction, const UInputAction* GamepadAction);

	static bool CalculateTargetWorldBounds(const AActor* Target,
		const TArray<TWeakObjectPtr<UMeshComponent>>& TrackedMeshes, FVector& Min, FVector& Max);
	static bool CalculateArmorWorldBounds(const AActor* Target,
		const TArray<TWeakObjectPtr<UMeshComponent>>& TrackedMeshes,
		const UBossArmorComponent* ArmorComponent, FName EntryId, FVector& Min, FVector& Max);
	static bool CalculateArmorLeaderWorldLocation(const AActor* Target,
		const UBossArmorComponent* ArmorComponent, FName EntryId, FVector& OutLocation);

protected:
    virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Whether an actor exposes a currently valid lock-on location. */
	virtual bool IsLockOnCandidate(const AActor* Actor) const;

	FVector GetTargetPoint(const AActor* Actor) const;

	/** Camera mode requested while locked on. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn")
	TSubclassOf<UTerCameraMode> LockOnCameraModeClass;

	/** Maximum distance to acquire or switch to a target. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="0.0", Units="cm"))
	float SearchRadius = 1500.0f;

	/** Maximum distance to automatically select a target outside the acquisition screen bounds. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="0.0", Units="cm"))
	float OffScreenAcquireRadius = 500.0f;

	/** Lock-on is released when the target is farther than this. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="0.0", Units="cm"))
	float BreakDistance = 2000.0f;

	/** Lock-on is released after the target stays off screen this long. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="0.0", Units="s"))
	float OffScreenReleaseTime = 0.5f;

	/** Screen border (fraction of the viewport) treated as off screen when acquiring a target. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="0.0", ClampMax="0.45"))
	float AcquireScreenMargin = 0.05f;

	/** Automatic target selection weight. 0 favors screen center only, 1 favors world distance. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="0.0", ClampMax="1.0", UIMin="0.0", UIMax="1.0"))
	float AutoTargetDistanceWeight = 1.0f;

	/** Candidates farther than this angle from the requested switch direction are ignored. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn", meta=(ClampMin="0.0", ClampMax="90.0", Units="deg"))
	float SwitchMaxAngle = 60.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn|Switch Input", meta=(ClampMin="0.0", ClampMax="1.0"))
	float GamepadSwitchThreshold = 0.7f;

	/** Must be lower than GamepadSwitchThreshold. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn|Switch Input", meta=(ClampMin="0.0", ClampMax="1.0"))
	float GamepadRearmThreshold = 0.3f;

	/** Magnitude of accumulated mouse action values, before BP look sensitivity. */
	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn|Switch Input", meta=(ClampMin="0.001"))
	float MouseSwitchThreshold = 6.0f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn|Switch Input", meta=(ClampMin="0.001", Units="s"))
	float MouseAccumulationWindow = 0.1f;

	UPROPERTY(EditDefaultsOnly, Category="Combat|LockOn|Switch Input", meta=(ClampMin="0.0", Units="s"))
	float MouseSwitchCooldown = 0.3f;

private:
	friend class FTerLockOnEntryTest;

	struct FLockOnListEntry
	{
		TWeakObjectPtr<AActor> Actor;
		// Sampled once when this actor enters the list. Positive is to the right.
		double SortAngle = 0.0;
	};

	bool IsPointInAcquireRange(const FVector& Location, double Distance,
		double* OutScreenCenterDistance = nullptr) const;
	TArray<FLockOnListEntry> GatherNewLockOnListEntries(const FVector& OwnerLocation) const;
	bool ContainsLockOnListActor(const AActor* Actor) const;
	double GetLockOnListSortAngle(const FVector& OwnerLocation, const AActor& Actor) const;
	void InsertLockOnListEntry(const FLockOnListEntry& Entry);
	void EnsureLockOnListContains(AActor* Actor);

	TArray<FLockOnListEntry> LockOnList;
	double LockOnListReferenceYaw = 0.0;

	void ResetSwitchInput();
	void UpdateSwitchInput();

	TWeakObjectPtr<UEnhancedInputComponent> LookInputComponent;
	UPROPERTY(Transient)
	TObjectPtr<const UInputAction> MouseLookAction;
	UPROPERTY(Transient)
	TObjectPtr<const UInputAction> GamepadLookAction;

	struct FMouseLookSample
	{
		double Time;
		FVector2D Input;
	};
	TArray<FMouseLookSample> MouseLookSamples;
	double NextMouseSwitchTime = 0.0;
	bool bGamepadSwitchArmed = false;

	// --- 액터 인스턴스별 기록은 오너 컴포넌트 수명 동안만 유지하며 몬스터 수명을 연장하지 않는다.
	TSet<TWeakObjectPtr<AActor>> CompletedLockOnTargets;

	APlayerController* GetOwningPlayerController() const;
	void SetPresentationOwner(APlayerController* NewPlayerController);
	// --- 로컬 락온 화면 효과 -----------------------------
	void StartLockOnHighlight(FName ArmorEntryId, bool bEntry);
	void StopLockOnHighlight();
	void BroadcastTargetChanged(APlayerController* PlayerController, AActor* Target);
	void HandleEntryCompletedMessage(FGameplayTag Channel,
		const FTerLockOnEntryCompletedMessage& Message);

	UFUNCTION()
	void HandleOwnerControllerChanged(APawn* Pawn, AController* OldController,
		AController* NewController);

	bool ProjectToScreen(const FVector& WorldLocation, FVector2D& OutScreenPosition, FVector2D& OutViewportSize) const;
	bool IsTargetPointVisible(const AActor* Target, const FVector& TargetLocation) const;
	AActor* FindBestTarget() const;
	void SetLockOnTarget(AActor* NewTarget);
	void SetLockOnSelection(AActor* NewTarget, FName PointId);
	void NormalizeLockOnPoint();

	// --- 로컬 락온 화면 효과 재생 상태 -----------------------------
	FTerScreenEffectHandle LockOnHighlightHandle;
	FTimerHandle ArmorFocusHighlightFallbackTimer;
	TWeakObjectPtr<AActor> HighlightTarget;
	FName HighlightArmorEntry = NAME_None;
	double HighlightStartTime = 0.0;
	double HighlightEndTime = -1.0;
	bool bHighlightingEntry = false;

	TWeakObjectPtr<AActor> LockOnTarget;
	FName LockOnPointId;
	UPROPERTY(Transient)
	TObjectPtr<UTerTargetInfoViewModel> TargetViewModel;
	TWeakObjectPtr<UTerTargetInfoViewModel> LastTargetViewModel;
	TWeakObjectPtr<APlayerController> PresentationPlayerController;
	FGameplayMessageListenerHandle EntryCompletedListener;
	FTerCameraRequestHandle LockOnCameraRequest;
	float OffScreenTime = 0.0f;
};
