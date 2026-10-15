#pragma once

#include "AbilitySystemInterface.h"
#include "GameplayTagContainer.h"
#include "Camera/TerCameraComponent.h"
#include "ModularPlayerController.h"
#include "TerPlayerController.generated.h"

class UAbilitySystemComponent;
class UTerPlayerAbilitySystemComponent;
class UTerInputConfig;
class UInputMappingContext;
class UTerTargetInfoWidget;
class UUserWidget;
class ATerSuget;
class UTerSugetPingWidget;
class UTerPauseMenuWidget;
struct FInputActionValue;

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
	bool IsAimingSugetPing() const { return PingCameraRequest.IsValid(); }
	bool GetSugetPingAimHit(FHitResult& Hit) const;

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

	UFUNCTION(BlueprintPure, Category="Ter|UI")
	bool IsPauseMenuOpen() const { return PauseMenu != nullptr; }

	/** Rebuilds the transient high-priority mappings used by saved modifier chords. */
	void RefreshInputChordMappings();

protected:
	virtual void BeginPlay() override;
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
	void CloseSugetCustomization();
	void BeginSugetPingAim();
	void EndSugetPingAim();
	void ConfirmSugetPing();
	FTerCameraRequestHandle PingCameraRequest;
	TWeakObjectPtr<UTerCameraComponent> PingCamera;
	TSet<FKey> ConsumedPingKeys;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Companion|Ping")
	TSubclassOf<UTerCameraMode> PingCameraModeClass;

	UPROPERTY(Transient)
	TObjectPtr<UTerSugetPingWidget> SugetPingWidget;

	UPROPERTY(EditDefaultsOnly, Category="Ter|UI|Pause")
	TSubclassOf<UTerPauseMenuWidget> PauseMenuClass;

	UPROPERTY(Transient)
	TObjectPtr<UTerPauseMenuWidget> PauseMenu;

	UFUNCTION()
	void HandlePauseMenuClosed();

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

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> RuntimeChordMappingContext;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Ter|Companion", meta=(AllowPrivateAccess="true"))
	TObjectPtr<ATerSuget> ActiveSuget;
	double LastPlayerInputAt = 0.0;
	TSet<FKey> HeldInputKeys;

};
