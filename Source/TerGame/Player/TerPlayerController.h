#pragma once

#include "AbilitySystemInterface.h"
#include "Camera/TerCameraComponent.h"
#include "GameplayTagContainer.h"
#include "HAL/IConsoleManager.h"
#include "ModularPlayerController.h"
#include "Containers/Ticker.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/TerLeaveGameTypes.h"
#include "Player/TerRespawnTypes.h"
#include "Player/TerCinematicTypes.h"
#include "UI/TerUIDialogBase.h"
#include "TerPlayerController.generated.h"

class UAbilitySystemComponent;
class UCommonActivatableWidget;
class UCommonActivatableWidgetContainerBase;
class IInputProcessor;
class ULocalPlayer;
class SWidget;
class UTerPlayerAbilitySystemComponent;
class UTerInputConfig;
class UUserWidget;
class ATerSuget;
class UTerSugetPingWidget;
class UTerSaveSlotPopupWidget;
class UTerDeathScreenWidget;
class UTerRebootWidget;
class UTerConfirmDialogWidget;
struct FTerSaveOperationCompletedMessage;
class UTerSugetCommandWheelWidget;
class UTerSugetLocationWidget;
class UTerInventoryScreen;
class UTerGameplayAbility_Rest;
class UTerRestMenuWidget;
class UTerTutorialComponent;
class UTerUIActivatableWidget;
struct FTerCombatStateMessage;
struct FTerRestPresentationMessage;
struct FInputActionValue;

UENUM(BlueprintType)
enum class ETerSugetWheelPresentation : uint8
{
	BlurredCenter UMETA(DisplayName="1 - Center / Background Blur"),
	ClearCenter UMETA(DisplayName="2 - Center / Clear Aim"),
	CameraShift UMETA(DisplayName="3 - Right Wheel / Clear View")
};

UENUM()
enum class ETerMenuOpenSource : uint8
{
	PauseMenu,
	RestMenu,
	Event
};

/**
 * Ter PlayerController. Registers the input config mappings per possession and
 * routes ability input to the PlayerState ASC by InputTag.
 */
UCLASS()
class TERGAME_API ATerPlayerController : public AModularPlayerController, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ATerPlayerController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	using AModularPlayerController::SetCinematicMode;
	virtual void SetCinematicMode(bool bInCinematicMode, bool bAffectsMovement, bool bAffectsTurning) override;

	//~IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~End of IAbilitySystemInterface

	UFUNCTION(BlueprintPure, Category="Ter|AbilitySystem")
	UTerPlayerAbilitySystemComponent* GetTerAbilitySystemComponent() const;

	UFUNCTION(BlueprintPure, Category="Ter|Companion")
	ATerSuget* GetActiveSuget() const { return ActiveSuget; }

	void RegisterActiveSuget(ATerSuget* Suget);
	void UnregisterActiveSuget(ATerSuget* Suget);
	float GetPlayerInactivitySeconds() const;
	void RegisterInventoryScreen(UTerInventoryScreen* Screen);
	void UnregisterInventoryScreen(UTerInventoryScreen* Screen);
	void SetPendingInventoryEntrySlot(FGameplayTag Slot);
	FGameplayTag ConsumePendingInventoryEntrySlot(const UTerInventoryScreen* Screen);
	bool IsInventoryOpen() const { return ActiveInventoryScreen.IsValid(); }
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	virtual void FlushPressedKeys() override;
	bool IsAimingSugetPing() const { return PingCameraRequest.IsValid(); }
	bool IsSugetCommandWheelOpen() const { return bSugetCommandWheelOpen; }
	UFUNCTION(BlueprintPure, Category="Ter|Companion|CommandWheel")
	bool IsSugetWheelLockOnActive() const;
	FVector2D GetSugetCommandWheelOffset() const { return SugetCommandWheelOffset; }
	const TArray<FText>& GetSugetCommandLabels() const { return SugetCommandLabels; }
	ETerSugetWheelPresentation GetSugetWheelPresentation() const { return SugetWheelPresentation; }
	bool GetSugetPingAimHit(FHitResult& Hit) const;
	/** Held click aim: a fixed world point, or the boss lock-on location acquired by dragging. */
	bool GetSugetHeldAimLocation(FVector& OutLocation) const;

	/** HUD owns placement/lifetime; controller supplies the existing gameplay input. */
	UFUNCTION(BlueprintCallable, Category="Ter|Companion|CommandWheel")
	void RegisterSugetCommandWheelWidget(UTerSugetCommandWheelWidget* Widget);

	UFUNCTION(BlueprintCallable, Category="Ter|Companion|CommandWheel")
	void UnregisterSugetCommandWheelWidget(UTerSugetCommandWheelWidget* Widget);

	UFUNCTION(BlueprintPure, Category="Ter|Companion|CommandWheel")
	UTerSugetCommandWheelWidget* GetSugetCommandWheelWidget() const;

	/** HUD owns placement/lifetime; controller supplies off-screen direction, meters and menu visibility. */
	UFUNCTION(BlueprintCallable, Category="Ter|Companion|Location")
	void RegisterSugetLocationWidget(UTerSugetLocationWidget* Widget);

	UFUNCTION(BlueprintCallable, Category="Ter|Companion|Location")
	void UnregisterSugetLocationWidget(UTerSugetLocationWidget* Widget);

	UFUNCTION(BlueprintPure, Category="Ter|Companion|Location")
	UTerSugetLocationWidget* GetSugetLocationWidget() const;

	UFUNCTION(BlueprintCallable, Category="Ter|Companion|CommandWheel")
	void SetSugetWheelPresentation(ETerSugetWheelPresentation Presentation);

	/** Development console: SugetWheelMode 1, 2 or 3. */
	UFUNCTION(Exec)
	void SugetWheelMode(int32 Mode);

	UFUNCTION(BlueprintCallable, Category="Ter|Companion")
	bool OpenSugetCustomization();

	/** Development console: SugetCustomize */
	UFUNCTION(Exec)
	void SugetCustomize();

	UFUNCTION(BlueprintCallable, Category="Ter|UI")
	bool TogglePauseMenu();

	/** Closes the pause menu together with every system/options screen opened from it. */
	UFUNCTION(BlueprintCallable, Category="Ter|UI")
	void ClosePauseMenu();
	/** Retains pause through menu closure until the accepted load and loading screen finish. */
	void WatchRuntimeLoad(int32 SlotIndex, TSubclassOf<UTerSaveSlotPopupWidget> PopupClass);

	UFUNCTION(BlueprintPure, Category="Ter|UI")
	bool IsPauseMenuOpen() const;
	bool IsRestMenuOpen() const;
	// --- 스킬 습득은 휴식 메뉴가 열려 있을 때만 된다(디버그 Bypass Menu Access 예외). 그 밖에서 연 스킬 화면은 확인 전용이다.
	bool CanLearnSkills() const;
	FSimpleMulticastDelegate& OnRestMenuActivated();

	// --- 메뉴 화면 태그(Ter.UI.Screen.*)로 지금 Menu 레이어에 있는 화면 위젯. 가려져 비활성인 것도 포함한다.
	UTerUIActivatableWidget* FindMenuScreenWidget(FGameplayTag Screen) const;
	bool TryOpenMenuScreen(FGameplayTag Screen, ETerMenuOpenSource Source, FText* OutBlockedReason = nullptr);
	bool CanOpenMenuScreen(FGameplayTag Screen, ETerMenuOpenSource Source, FText* OutBlockedReason = nullptr) const;

	/** Popup-only ownership. Existing menu/load owners retain their current lifecycle. */
	bool AcquirePopupPause(FGuid RequestId);
	void ReleasePopupPause(FGuid RequestId);

	// --- FrontEnd extension instances register for state delivery; the controller never creates them.
	void RegisterDeathScreen(UTerDeathScreenWidget* Widget);
	void UnregisterDeathScreen(UTerDeathScreenWidget* Widget);
	void RegisterRebootWidget(UTerRebootWidget* Widget);
	void UnregisterRebootWidget(UTerRebootWidget* Widget);

	/** Call after initial confirmation. False means not accepted; never leaves on rejection. */
	UFUNCTION(BlueprintCallable, Category="Ter|UI|LeaveGame")
	bool RequestLeaveGame(ETerLeaveGameAction Action, bool bSaveBeforeLeaving, UObject* RequestOwner,
		TSubclassOf<UTerConfirmDialogWidget> FailureDialogClass, TSoftObjectPtr<UWorld> TitleMap);

	/** Call when the requesting screen closes. Does not cancel disk writes already in flight. */
	UFUNCTION(BlueprintCallable, Category="Ter|UI|LeaveGame")
	void CancelLeaveGame(UObject* RequestOwner);

	UFUNCTION(BlueprintPure, Category="Ter|UI|LeaveGame")
	bool IsLeaveGamePending() const { return LeaveGameState != ETerLeaveGameState::Idle; }

	UFUNCTION(BlueprintPure, Category="Ter|UI|LeaveGame")
	ETerLeaveGameState GetLeaveGameState() const { return LeaveGameState; }

	UFUNCTION(BlueprintPure, Category="Ter|UI|LeaveGame")
	bool SupportsSaveBeforeLeaving() const;

	/** R7 entry. True means accepted; only a dead authoritative player may request respawn. */
	UFUNCTION(BlueprintCallable, Category="Ter|Respawn")
	bool RequestRespawn();
	UFUNCTION(BlueprintPure, Category="Ter|Respawn")
	ETerPlayerTransitionState GetPlayerTransitionState() const;
	/** Reusable R7 fade. Completion/cancellation uses Ter.Player.Message.ScreenFade.Completed. */
	UFUNCTION(BlueprintCallable, Category="Ter|Presentation")
	bool RequestScreenFade(bool bToBlack, float Duration = 0.35f);
	UFUNCTION(BlueprintCallable, Category="Ter|Presentation")
	void CancelScreenFade();
	UFUNCTION(BlueprintPure, Category="Ter|Presentation")
	bool IsScreenFadeActive() const { return ScreenFadeTicker.IsValid(); }
	bool IsScreenCovered() const { return ScreenFadeAlpha >= 1.0f; }
	bool IsTransitionInputBlocked() const
	{
		return bLoadingInputBlocked || bTransitionInputBlocked || bCinematicInputBlocked
			|| IsScreenFadeActive() || ScreenFadeAlpha > 0.0f;
	}
	void SetTransitionInputBlocked(bool bBlocked);
	void PrepareForPlayerTransition();
	bool HasCinematicOwner() const;

	/** One local cinematic owns camera/input at a time, including its asynchronous load and return. */
	bool TryAcquireCinematic(UObject* CinematicRequester, FGuid SessionId, FGuid RequestId,
		FTerCanSkipCinematic CanSkip, FTerRequestCinematicSkip RequestSkip);
	bool OwnsCinematic(const UObject* CinematicRequester, FGuid RequestId) const;
	void SetCinematicInputActive(const UObject* CinematicRequester, FGuid RequestId, bool bActive);
	void ReleaseCinematic(const UObject* CinematicRequester, FGuid RequestId);
	void NotifyCinematicReadinessChanged(const UObject* Requester, FGuid RequestId);
	void HandleCinematicKey(FKey Key, EInputEvent Event);

	/** Turn the defender to the supplied direction or track the supplied target. */
	void FaceGuardImpact(APawn* Defender, const FVector& FallbackDirection, AActor* FacingTarget);

	UFUNCTION(BlueprintPure, Category="Ter|Cinematic")
	FTerCinematicSkipState GetCinematicSkipState() const;

protected:
	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	//~APlayerController interface
	virtual void SetupInputComponent() override;
	//~End of APlayerController interface

	//~AController interface
	virtual void SetPawn(APawn* InPawn) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void OnRep_PlayerState() override;
	//~End of AController interface

	// --- 팝업 표시 요청을 UI Extension 화면으로 연다. 로컬 PC에서만 구독한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|UI")
	TObjectPtr<class UTerPopupPresenterComponent> PopupPresenter;

private:
	UFUNCTION(Client, Reliable)
	void ClientFaceGuardImpact(APawn* Defender, double TargetYaw, AActor* FacingTarget);
	void UpdateGuardFacing();
	TWeakObjectPtr<APawn> GuardFacingPawn;
	TWeakObjectPtr<AActor> GuardFacingTarget;
	double GuardFacingStartTime = 0.0;
	double GuardFacingStartPawnYaw = 0.0;
	double GuardFacingTargetYaw = 0.0;

	void InitializeCinematicInput();
	void ShutdownCinematicInput();
	bool IsCinematicInputAvailable() const;
	void ResetCinematicHold();
	void UpdateCinematicHold();
	void PublishCinematicSkipState();
	void HandleCinematicStateRequest(FGameplayTag Channel, const FTerCinematicSkipStateRequest& Request);
	void RefreshCinematicDebugDisplay();
	void UpdateCinematicDebugDisplay();
	FConsoleVariableSinkHandle CinematicDebugConsoleSink;
	FTimerHandle CinematicDebugTimer;
	TWeakObjectPtr<UObject> CinematicOwner;
	FGuid CinematicSessionId;
	FGuid CinematicRequestId;
	FTerCanSkipCinematic CanSkipCinematic;
	FTerRequestCinematicSkip RequestCinematicSkip;
	FGameplayMessageListenerHandle CinematicStateListener;
	FTimerHandle CinematicHoldTimer;
	FKey CinematicHeldKey;
	double CinematicHoldStartedAt = 0.0;
	bool bCinematicInputBlocked = false;
	bool bCinematicPromptVisible = false;
	bool bCinematicSkipRequested = false;
	bool bCinematicShuttingDown = false;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Cinematic", meta=(ClampMin="0.01", Units="s"))
	float CinematicSkipHoldDuration = 3.0f;

	friend class FTerLoadingInputTest;
	friend class ATerGameMode;
	bool RequestScreenFadeInternal(bool bToBlack, float Duration, bool bDeathPresentation = false);
	void CancelScreenFadeInternal();
	bool TickScreenFade(float DeltaTime);
	void UpdateTransitionInputBlocker();
	void HandleLoadingVisibilityChanged(bool bVisible);
	FDelegateHandle LoadingVisibilityHandle;
	bool bLoadingInputBlocked = false;
	void BroadcastScreenFade(bool bCancelled);
	void RefreshDeathPresentation();
	bool HandleDeathScreenDelay(float DeltaTime);
	FTSTicker::FDelegateHandle DeathScreenDelayTicker;
	bool bDeathScreenDelayComplete = false;
	void StopDeathPresentation();
	void RemoveDeathCameraRequest();
	void RefreshDeathCameraRequest(UTerPlayerAbilitySystemComponent* ASC);
	FTerCameraRequestHandle DeathCameraRequest;
	TWeakObjectPtr<UTerCameraComponent> DeathCamera;
	bool bMissingDeathCameraWarned = false;
	TWeakObjectPtr<AActor> DeathPresentationAvatar;

	void RemoveDeathScreen();
	void HandleDeathTagChanged(FGameplayTag Tag, int32 Count);
	TWeakObjectPtr<UTerPlayerAbilitySystemComponent> DeathPresentationASC;
	FDelegateHandle DeathPresentationHandle;
	TWeakObjectPtr<UTerDeathScreenWidget> DeathScreen;
	TWeakObjectPtr<UTerRebootWidget> RebootWidget;
	bool bDeathTransitionPresentation = false;
	TSharedPtr<SWidget> ScreenFadeWidget;
	TSharedPtr<IInputProcessor> TransitionInputProcessor;
	FTSTicker::FDelegateHandle ScreenFadeTicker;
	double ScreenFadeStartedAt = 0.0;
	float ScreenFadeAlpha = 0.0f;
	float ScreenFadeFrom = 0.0f;
	float ScreenFadeTo = 0.0f;
	float ScreenFadeDuration = 0.0f;
	bool bTransitionInputBlocked = false;
	bool bTransitionIgnoredInput = false;
	UPROPERTY(Transient)
	TObjectPtr<UTerSugetLocationWidget> SugetLocationWidget;

	UPROPERTY(Transient)
	TObjectPtr<UTerSugetLocationWidget> ExternalLocationWidget;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Companion|Location", meta=(AllowPrivateAccess="true", ClampMin="0.0", Units="cm"))
	float SugetLocationMinDistance = 350.0f;

	void UpdateSugetLocationWidget();

	void CloseSugetCustomization();
	void BeginSugetPingAim();
	void EndSugetPingAim();
	void ConfirmSugetPing();
	void OpenSugetCommandWheel();
	void CloseSugetCommandWheel(bool bNotifyCancellation = true);
	TWeakObjectPtr<class UTerLockOnComponent> SugetWheelLockOnComponent;
	void UpdateSugetCommandWheelWidget();
	FTerCameraRequestHandle PingCameraRequest;
	TWeakObjectPtr<UTerCameraComponent> PingCamera;
	TSet<FKey> ConsumedPingKeys;
	bool bSugetPingClickHeld = false;
	bool bSugetCommandWheelOpen = false;
	FVector2D SugetCommandWheelOffset = FVector2D::ZeroVector;
	FHitResult CommandWheelAimHit;
	bool bHasCommandWheelAimHit = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Companion|CommandWheel", meta=(AllowPrivateAccess="true"))
	ETerSugetWheelPresentation SugetWheelPresentation = ETerSugetWheelPresentation::CameraShift;

	/** Clockwise from twelve o'clock. The wheel keeps at least two slots. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Ter|Companion|CommandWheel", meta=(AllowPrivateAccess="true"))
	TArray<FText> SugetCommandLabels;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Companion|Ping", meta=(AllowPrivateAccess="true"))
	TSubclassOf<UTerSugetPingWidget> SugetPingWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UTerSugetPingWidget> SugetPingWidget;

	UPROPERTY(Transient)
	TObjectPtr<UTerSugetCommandWheelWidget> ExternalCommandWheelWidget;

	UFUNCTION()
	void HandlePauseMenuClosed();
	void HandleMenuCombatState(FGameplayTag Channel, const FTerCombatStateMessage& Message);
	FGameplayMessageListenerHandle MenuCombatStateListener;
	TMap<FGameplayTag, TWeakObjectPtr<UTerUIActivatableWidget>> CombatRestrictedMenuScreens;

	void BeginGameplayAudio();
	void EndGameplayAudio();
	void ObserveMenuAudioLayer(ULocalPlayer* LocalPlayer);
	void OnAudioMenuWidgetChanged(UCommonActivatableWidget* Widget);
	void UpdateGameplayAudio();
	FDelegateHandle AudioRootLayoutAddedHandle;
	FDelegateHandle AudioMenuChangedHandle;
	TWeakObjectPtr<UCommonActivatableWidgetContainerBase> AudioMenuLayer;
	TWeakObjectPtr<UTerGameplayAbility_Rest> AudioRestSession;

	friend class UTerRestMenuWidget;
	friend class UTerGameplayAbility_Rest;
	friend class UTerTutorialComponent;
	bool TryOpenTutorialRestSkillTree(FText* OutBlockedReason);
	bool TryOpenMenuScreenInternal(FGameplayTag Screen, ETerMenuOpenSource Source,
		bool bFromRestMenu, FText* OutBlockedReason);
	void HandleRestPresentation(FGameplayTag Channel, const FTerRestPresentationMessage& Message);
	void HandleRestMenuActivated(const UTerRestMenuWidget* Widget);
	void HandleRestMenuBack();
	void CloseRestMenu();
	void ResetRestMenuChild();
	void ResetRestMenuTracking();
	FGameplayMessageListenerHandle RestPresentationListener;
	TWeakObjectPtr<UTerGameplayAbility_Rest> RestMenuSession;
	FSimpleMulticastDelegate RestMenuActivated;
	TWeakObjectPtr<UTerRestMenuWidget> RestMenu;
	TWeakObjectPtr<UTerUIActivatableWidget> RestMenuChild;
	FGameplayTag RestMenuChildExtension;
	FDelegateHandle RestMenuChildActivationHandle;

	void HandleRuntimeLoadCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message);
	bool TickLoadFailurePopup(float DeltaTime);
	void ReleaseRuntimeLoadPause();
	UFUNCTION() void HandleLoadFailurePopupClosed();
	FGameplayMessageListenerHandle RuntimeLoadListener;
	FTSTicker::FDelegateHandle LoadFailureTicker;
	int32 WatchedLoadSlot = INDEX_NONE;
	bool bRuntimeLoadHoldsPause = false;
	TSet<FGuid> PopupPauseRequests;
	bool bRuntimeLoadSucceeded = false;
	UPROPERTY(Transient) TSubclassOf<UTerSaveSlotPopupWidget> LoadFailurePopupClass;
	UPROPERTY(Transient) TObjectPtr<UTerSaveSlotPopupWidget> LoadFailurePopup;
	void UpdateSugetMarkerVisibility();

	void ResetLeaveGame();
	void SetLeaveGameState(ETerLeaveGameState State);
	void HandleLeaveGameSaveCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message);
	void DeferLeaveGameResult(bool bSuccess);
	bool TickLeaveGameResult(float DeltaTime);
	bool IsLeaveGameContextValid() const;
	UFUNCTION() void HandleLeaveGameFailureResult(ETerUIDialogResult Result);
	FGameplayMessageListenerHandle LeaveGameSaveListener;
	FTSTicker::FDelegateHandle LeaveGameTicker;
	FGuid LeaveGameSaveRequestId;
	TWeakObjectPtr<UObject> LeaveGameOwner;
	TWeakObjectPtr<APawn> LeaveGamePawn;
	TWeakObjectPtr<UWorld> LeaveGameWorld;
	ETerLeaveGameAction LeaveGameAction = ETerLeaveGameAction::Quit;
	ETerLeaveGameState LeaveGameState = ETerLeaveGameState::Idle;
	bool bLeaveGameSaveSucceeded = false;
	bool bResettingLeaveGame = false;
	UPROPERTY(Transient) TSoftObjectPtr<UWorld> LeaveGameTitleMap;
	UPROPERTY(Transient) TSubclassOf<UTerConfirmDialogWidget> LeaveGameFailureDialogClass;
	UPROPERTY(Transient) TObjectPtr<UTerConfirmDialogWidget> LeaveGameFailureDialog;

	void AddInputMappings();
	void RemoveInputMappings();
	void InitializePawnLookInput();

	void Input_AbilityInputTagPressed(FGameplayTag InputTag);
	void Input_AbilityInputTagReleased(FGameplayTag InputTag);
	void Input_LockOn();
	void Input_Respawn();
	void Input_Scan();
	void Input_InteractionWheel(const FInputActionValue& Value);
	void Input_CameraWheel(const FInputActionValue& Value);
	/** Returns true when lock-on owns the wheel, even if no alternative target is found. */
	bool TrySwitchLockOnTargetFromWheel(float WheelDelta);
	void Input_QuickBarSlot(int32 SlotIndex);

	UPROPERTY(EditDefaultsOnly, Category="Ter|Input")
	TObjectPtr<const UTerInputConfig> InputConfig;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Ter|Companion", meta=(AllowPrivateAccess="true"))
	TObjectPtr<ATerSuget> ActiveSuget;
	double LastPlayerInputAt = 0.0;
	TWeakObjectPtr<UTerInventoryScreen> ActiveInventoryScreen;
	TWeakObjectPtr<UTerInventoryScreen> PendingInventoryEntryScreen;
	FGameplayTag PendingInventoryEntrySlot;
	TSet<FKey> HeldInputKeys;

};
