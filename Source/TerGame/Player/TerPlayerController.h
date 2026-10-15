#pragma once

#include "AbilitySystemInterface.h"
#include "Camera/TerCameraComponent.h"
#include "GameplayTagContainer.h"
#include "Camera/TerCameraComponent.h"
#include "ModularPlayerController.h"
#include "Containers/Ticker.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerPlayerController.generated.h"

class UAbilitySystemComponent;
class UTerPlayerAbilitySystemComponent;
class UTerInputConfig;
class UTerTargetInfoWidget;
class UUserWidget;
class ATerSuget;
class UTerSugetPingWidget;
class UTerPauseMenuWidget;
class UTerSaveSlotPopupWidget;
struct FTerSaveOperationCompletedMessage;
class UTerSugetCommandWheelWidget;
class UTerSugetLocationWidget;
class UTerInventoryScreen;
struct FInputActionValue;

UENUM(BlueprintType)
enum class ETerSugetWheelPresentation : uint8
{
	BlurredCenter UMETA(DisplayName="1 - Center / Background Blur"),
	ClearCenter UMETA(DisplayName="2 - Center / Clear Aim"),
	CameraShift UMETA(DisplayName="3 - Right Wheel / Clear View")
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
	bool IsPauseMenuOpen() const { return PauseMenu != nullptr; }

	// --- TerUI Menu 레이어에 표시할 인벤토리 WBP. TerInventoryScreen을 부모로 사용한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|UI|Inventory")
	TSubclassOf<UTerInventoryScreen> InventoryWidgetClass;

	// --- 메뉴를 열 때 요청할 카메라 모드. 비워 두면 카메라를 변경하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|UI|Inventory")
	TSubclassOf<UTerCameraMode> InventoryCameraMode;

	// --- 인벤토리 카메라 모드에 적용할 프로필.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|UI|Inventory",
		meta=(Categories="Ter.Camera.Profile"))
	FGameplayTag InventoryCameraProfile;

	// --- 게임을 멈추지 않고 인벤토리와 메뉴 카메라를 함께 열고 닫는다.
	UFUNCTION(BlueprintCallable, Category="Ter|UI|Inventory")
	void ToggleInventory();

	UFUNCTION(BlueprintCallable, Category="Ter|UI|Inventory")
	void OpenInventory();

	UFUNCTION(BlueprintCallable, Category="Ter|UI|Inventory")
	void CloseInventory();

	UFUNCTION(BlueprintPure, Category="Ter|UI|Inventory")
	bool IsInventoryOpen() const;

	// --- 열린 인벤토리 카메라의 태그만 변경한다. 빈 태그는 기본 전신 프로필로 복귀한다.
	UFUNCTION(BlueprintCallable, Category="Ter|UI|Inventory")
	bool SetInventoryCameraProfile(FGameplayTag ProfileTag);

	// --- 열린 메뉴에서도 현재 Inventory 액션에 매핑된 키로 닫을 수 있도록 조회한다.
	bool IsInventoryToggleKey(const FKey& Key) const;

protected:
	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** BP: 타겟 내용 WBP 또는 공통 효과 위젯에 타겟 내용을 탑재한 HUD WBP. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|UI|LockOn")
	TSubclassOf<UUserWidget> LockOnHUDClass;

	/** BP: 컨트롤러가 소유하는 전체 타겟·장갑 HUD입니다. */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Ter|UI|LockOn")
	TObjectPtr<UTerTargetInfoWidget> LockOnHUD;

	//~APlayerController interface
	virtual void SetupInputComponent() override;
	//~End of APlayerController interface

	//~AController interface
	virtual void SetPawn(APawn* InPawn) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	//~End of AController interface

private:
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

	UPROPERTY(EditDefaultsOnly, Category="Ter|Companion|Ping")
	TSubclassOf<UTerCameraMode> PingCameraModeClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Companion|Ping", meta=(AllowPrivateAccess="true"))
	TSubclassOf<UTerSugetPingWidget> SugetPingWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UTerSugetPingWidget> SugetPingWidget;

	UPROPERTY(Transient)
	TObjectPtr<UTerSugetCommandWheelWidget> ExternalCommandWheelWidget;

	UPROPERTY(EditDefaultsOnly, Category="Ter|UI|Pause")
	TSubclassOf<UTerPauseMenuWidget> PauseMenuClass;

	UPROPERTY(Transient)
	TObjectPtr<UTerPauseMenuWidget> PauseMenu;

	UFUNCTION()
	void HandlePauseMenuClosed();
	void HandleRuntimeLoadCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message);
	bool TickLoadFailurePopup(float DeltaTime);
	void ReleaseRuntimeLoadPause();
	UFUNCTION() void HandleLoadFailurePopupClosed();
	FGameplayMessageListenerHandle RuntimeLoadListener;
	FTSTicker::FDelegateHandle LoadFailureTicker;
	int32 WatchedLoadSlot = INDEX_NONE;
	bool bRuntimeLoadHoldsPause = false;
	bool bRuntimeLoadSucceeded = false;
	UPROPERTY(Transient) TSubclassOf<UTerSaveSlotPopupWidget> LoadFailurePopupClass;
	UPROPERTY(Transient) TObjectPtr<UTerSaveSlotPopupWidget> LoadFailurePopup;
	void UpdateSugetMarkerVisibility();

	/** Designer에서 구성한 락온 HUD 루트. 내용 위젯의 수명도 함께 유지합니다. */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> LockOnHUDRoot;

	void AddInputMappings();
	void RemoveInputMappings();
	void InitializePawnLookInput();

	void Input_AbilityInputTagPressed(FGameplayTag InputTag);
	void Input_AbilityInputTagReleased(FGameplayTag InputTag);
	void Input_LockOn();
	void Input_Scan();
	void Input_InteractionWheel(const FInputActionValue& Value);
	void Input_QuickBarSlot(int32 SlotIndex);

	UPROPERTY(EditDefaultsOnly, Category="Ter|Input")
	TObjectPtr<const UTerInputConfig> InputConfig;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Ter|Companion", meta=(AllowPrivateAccess="true"))
	TObjectPtr<ATerSuget> ActiveSuget;
	double LastPlayerInputAt = 0.0;
	TSet<FKey> HeldInputKeys;

};
