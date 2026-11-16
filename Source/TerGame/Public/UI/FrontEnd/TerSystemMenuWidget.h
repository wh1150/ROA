#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIActivatableWidget.h"
#include "UI/TerUIDialogBase.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerSystemMenuWidget.generated.h"

class UButton;
class UTextBlock;
class UTerConfirmDialogWidget;
class UTerKeyHintWidget;
class UTerMenuTabWidget;
class UTerSaveSlotPopupWidget;
class UTerSettingsWidget;
struct FTerLeaveGameStateMessage;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerSystemMenuClosed);

/** Pause > System settings: save, load, options, return to title, quit. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerSystemMenuWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()

public:
	UTerSystemMenuWidget(const FObjectInitializer& ObjectInitializer);

	/** Closes this menu and anything opened from it. */
	UFUNCTION(BlueprintCallable, Category="Ter|SystemMenu")
	void CloseMenu();

	UPROPERTY(BlueprintAssignable, Category="Ter|SystemMenu")
	FTerSystemMenuClosed OnClosed;

	UPROPERTY(EditDefaultsOnly, Category="Ter|SystemMenu")
	TSubclassOf<UTerSettingsWidget> SettingsWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category="Ter|SystemMenu")
	TSubclassOf<UTerSaveSlotPopupWidget> SaveSlotPopupClass;

	UPROPERTY(EditDefaultsOnly, Category="Ter|SystemMenu")
	TSubclassOf<UTerConfirmDialogWidget> ConfirmDialogClass;

	UPROPERTY(EditDefaultsOnly, Category="Ter|SystemMenu")
	TSoftObjectPtr<UWorld> TitleMap = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Ter/Map/L_MainMenu.L_MainMenu")));

	/** Applies to both existing Title and Quit buttons. Unsupported Experiences always skip saving. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|SystemMenu")
	bool bSaveBeforeLeaving = true;

	UFUNCTION(BlueprintPure, Category="Ter|SystemMenu")
	bool IsWaitingToLeaveGame() const;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual FReply NativeOnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual bool NativeOnHandleBackAction() override;

	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerMenuTabWidget> SaveButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerMenuTabWidget> LoadButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerMenuTabWidget> OptionsButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerMenuTabWidget> TitleButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerMenuTabWidget> QuitButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTerKeyHintWidget> BackHint;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTerKeyHintWidget> ConfirmHint;

private:
	UFUNCTION()
	void HandleKeyHintConfirm();
	enum class EPendingAction : uint8 { None, ReturnToTitle, Quit };

	void OpenSlotPopup(bool bSaveMode);
	void RequestConfirmation(EPendingAction Action);
	void CloseChildren();
	void HandleLeaveGameStateChanged(FGameplayTag Channel, const FTerLeaveGameStateMessage& Message);
	void RefreshLeaveGameState();
	UFUNCTION() void OpenSave() { OpenSlotPopup(true); }
	UFUNCTION() void OpenLoad() { OpenSlotPopup(false); }
	UFUNCTION() void OpenOptions();
	UFUNCTION() void ReturnToTitle() { RequestConfirmation(EPendingAction::ReturnToTitle); }
	UFUNCTION() void QuitGame() { RequestConfirmation(EPendingAction::Quit); }
	UFUNCTION() void HandleSettingsClosed();
	UFUNCTION() void HandleSlotPopupClosed();
	UFUNCTION() void HandleConfirmResult(ETerUIDialogResult Result);

	UPROPERTY(Transient) TObjectPtr<UTerSettingsWidget> SettingsPanel;
	UPROPERTY(Transient) TObjectPtr<UTerSaveSlotPopupWidget> SlotPopup;
	UPROPERTY(Transient) TObjectPtr<UTerConfirmDialogWidget> PendingDialog;
	TWeakObjectPtr<UWidget> LastFocusedButton;
	EPendingAction PendingAction = EPendingAction::None;
	FGameplayMessageListenerHandle LeaveGameStateListener;
};
