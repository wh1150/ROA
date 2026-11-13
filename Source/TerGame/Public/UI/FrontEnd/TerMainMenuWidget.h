#pragma once

#include "CoreMinimal.h"
#include "Components/Button.h"
#include "CommonInputBaseTypes.h"
#include "CommonInputTypeEnum.h"
#include "GameFramework/GameUserSettings.h"
#include "NativeGameplayTags.h"
#include "AudioMixerBlueprintLibrary.h"
#include "UI/TerUIActivatableWidget.h"
#include "UI/TerUIDialogBase.h"
#include "TerMainMenuWidget.generated.h"

class UCheckBox;
class UImage;
class UOverlay;
class UScrollBox;
class UTextBlock;
class UTerConfirmDialogWidget;
class UTerControllerDiagramWidget;
class UTerKeyHintWidget;
class UTerStepSlider;
class UTerUIRowSkin;
class UVerticalBox;
class UWidgetSwitcher;
class UEnhancedInputUserSettings;
class UTerGameUserSettings;
class UTerUserFacingExperienceDefinition;
class UTerUIManagerSubsystem;

namespace TerFrontEndTags
{
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StartInCurrentLevel);
}

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerSettingsClosed);

/** Project CommonUI input container. */
UCLASS()
class TERGAME_API UTerCommonUIInputData : public UCommonUIInputData
{
	GENERATED_BODY()
};

class UTerSettingsKeyBindButton;
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerRebindRequested, UTerSettingsKeyBindButton*, Button);

/** Focusable key binding button carrying the Enhanced Input mapping it edits. */
UCLASS()
class TERGAME_API UTerSettingsKeyBindButton : public UButton
{
	GENERATED_BODY()
public:
	UTerSettingsKeyBindButton(const FObjectInitializer& ObjectInitializer);
	UPROPERTY() FName MappingName;
	UPROPERTY() int32 MappingSlot = 0;
	UPROPERTY() FText ActionLabel;
	UPROPERTY() FKey CurrentKey;
	UPROPERTY() bool bLocked = false;
	UPROPERTY(BlueprintAssignable) FTerRebindRequested OnRebindRequested;
private:
	UFUNCTION() void HandleClicked();
};

/**
 * Focusable value button for a fixed option list, replacing the dropdown.
 * Selecting it asks the settings panel to open the option popup; its TextBlock content shows the value.
 */
UCLASS()
class TERGAME_API UTerSettingsChoiceButton : public UButton
{
	GENERATED_BODY()
public:
	UTerSettingsChoiceButton(const FObjectInitializer& ObjectInitializer);
	void ClearOptions();
	void AddOption(const FString& Option);
	const TArray<FString>& GetOptions() const { return Options; }
	int32 GetOptionCount() const { return Options.Num(); }
	int32 GetSelectedIndex() const { return SelectedIndex; }
	FString GetSelectedOption() const { return Options.IsValidIndex(SelectedIndex) ? Options[SelectedIndex] : FString(); }
	/** Shows the option without broadcasting OnSelectionChanged. */
	void SetSelectedIndex(int32 Index);
	/** Selects the option and broadcasts OnSelectionChanged when it differs. */
	void CommitSelection(int32 Index);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnChoiceEvent, UTerSettingsChoiceButton*);
	FOnChoiceEvent OnSelectionChanged;
	FOnChoiceEvent OnPopupRequested;
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
private:
	UFUNCTION() void HandleClicked();
	void RefreshValueText();
	TArray<FString> Options;
	int32 SelectedIndex = INDEX_NONE;
};

/** One row of the option popup. */
UCLASS()
class TERGAME_API UTerSettingsPopupOption : public UButton
{
	GENERATED_BODY()
public:
	UTerSettingsPopupOption(const FObjectInitializer& ObjectInitializer);
	int32 OptionIndex = INDEX_NONE;
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnPicked, int32);
	FOnPicked OnPicked;
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
private:
	UFUNCTION() void HandleClicked();
};

/** Live widgets for one keyboard mapping row, retained so a rebind can update it in place. */
struct FTerKeyBindingRowWidgets
{
	FText DisplayName;
	TWeakObjectPtr<UWidget> Root;
	TWeakObjectPtr<UTerUIRowSkin> Skin;
	TWeakObjectPtr<UTextBlock> Label;
	TArray<TWeakObjectPtr<UTerSettingsKeyBindButton>> Buttons;
};

/**
 * Designer-authored settings panel in three columns: categories, the selected category's items, and a description.
 * Focus moves category <-> items <-> option popup and wraps inside each column. Every change is applied and saved
 * immediately; only resolution, window mode and monitor wait for a 15-second keep/revert confirmation.
 */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerSettingsWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()
public:
	UTerSettingsWidget(const FObjectInitializer& ObjectInitializer);
	/** Language, Gameplay, Camera, Screen, Audio, Misc, Controls. Shows the page without moving focus. */
	UFUNCTION(BlueprintCallable, Category="Ter|Settings")
	void SelectTab(FName Tab);
	/** Writes the shown values to the user settings and saves them. Called after every change. */
	UFUNCTION(BlueprintCallable, Category="Ter|Settings")
	void ApplyChanges();
	UFUNCTION(BlueprintCallable, Category="Ter|Settings")
	void CloseSettings();
	UFUNCTION(BlueprintCallable, Category="Ter|Settings")
	void ConfirmDisplay();
	UFUNCTION(BlueprintCallable, Category="Ter|Settings")
	void RevertDisplay();
	/** Restores defaults without the warning popup: the current category, or everything including key bindings. */
	void ResetToDefaults(bool bAllCategories);
	/** One back step: rebind prompt, option popup, display confirmation, items -> categories, then the panel itself. */
	bool HandleBackStep();
	bool IsChoicePopupOpen() const;
	/** Key capture while waiting for a new binding; runs ahead of CommonUI so gamepad Accept can be assigned. */
	bool HandleRebindKeyDown(const FKeyEvent& Event);
	bool HandleRebindKeyUp(const FKeyEvent& Event);
	UPROPERTY(BlueprintAssignable, Category="Ter|Settings")
	FTerSettingsClosed OnClosed;
	/** Warning shown before a reset. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Settings")
	TSubclassOf<UTerConfirmDialogWidget> ConfirmDialogClass;
	static const TArray<FName>& GetTabNames();
protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual bool NativeOnHandleBackAction() override;

	// Left column. Category buttons take focus; Up/Down wraps, Accept/Right enters the items.
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabLanguage;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabGameplay;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabCamera;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabScreen;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabAudio;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabMisc;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabControls;
	// Center column
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidgetSwitcher> SettingsPages;
	/** Shared WBP_Panel_Frame around the three columns (intro on open, row boot on category change). */
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<class UTerUIPanelFrame> OptionsFrame;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> LanguagePage;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> CameraPage;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> ScreenPage;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> AudioPage;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> ControlsPage;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> PlaceholderPage;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UScrollBox> SettingsScroll;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> PageTitle;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> PlaceholderText;
	// Right column
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> DescriptionTitle;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> DescriptionText;

	// Language
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerSettingsChoiceButton> Language;

	// Camera. Distances and zoom speed are stored only; the camera does not read them yet.
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UCheckBox> InvertLookX;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UCheckBox> InvertLookY;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> LookSpeedX;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> LookSpeedY;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> CameraDefaultDistance;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> CameraCombatDistance;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> CameraZoomSpeed;

	// Screen
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> Brightness;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> BrightnessPanel;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerSettingsChoiceButton> GraphicsMode;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerSettingsChoiceButton> WindowMode;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerSettingsChoiceButton> Resolution;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerSettingsChoiceButton> Monitor;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UCheckBox> VSync;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> WindowModeBounds;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> ResolutionBounds;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> MonitorBounds;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> VSyncBounds;

	// Audio
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> MusicVolume;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> EffectsVolume;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> DialogueVolume;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerSettingsChoiceButton> AudioOutput;

	// Controls. Keyboard shows the KeyBindingsList rows; a gamepad shows the controller diagram instead.
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> MouseSensitivity;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> GamepadSensitivity;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> GamepadDeadZone;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UCheckBox> VibrationEnabled;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> VibrationIntensity;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UVerticalBox> KeyBindingsList;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> KeyBindingsHeader;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> ControlsDeviceTitle;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerControllerDiagramWidget> ControllerDiagram;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> RebindModal;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> RebindModalPrompt;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> RebindModalError;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTerKeyHintWidget> RebindCancelHint;

	// Option popup replacing dropdown lists
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> ChoicePopup;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> ChoicePopupTitle;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UScrollBox> ChoicePopupScroll;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UVerticalBox> ChoicePopupList;

	// Footer: reset all, reset category, select and back are always available.
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerKeyHintWidget> ResetAllHint;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerKeyHintWidget> ResetHint;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerKeyHintWidget> ConfirmHint;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerKeyHintWidget> BackHint;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ResetAllButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ResetButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> BackButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ConfirmButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> RevertButton;
private:
	enum class EFocusColumn : uint8 { Categories, Items, Popup };

	void LoadValues();
	void LoadLanguageOptions();
	void LoadMonitorOptions();
	void RequestAudioOutputDevices();
	void ConfigureSliders();
	void UpdateSliderLabels();
	void SyncKeyBindingRows();
	bool RefreshKeyBindingRows(FName MappingName, FName AdditionalMappingName = NAME_None);
	void HandleInputMethodChanged(ECommonInputType NewInputType);
	void UpdateDevicePresentation();
	void UpdateBindingDescription(const FText& ActionLabel, FName MappingName, bool bLocked);
	void TrackFocus();
	void ShowDescription(const FText& Title, const FText& Text);
	void ShowItemDescription(UWidget* Item);
	void ShowCategoryDescription();
	/** Focusable items of a tab as navigation rows (key binding rows hold one or two buttons). */
	TArray<TArray<UWidget*>> GetNavigationRows(FName Tab) const;
	TArray<UWidget*> GetFocusWidgetsForTab(FName Tab) const;
	void RefreshNavigation();
	UButton* GetTabButton(FName Tab) const;
	void FocusCategories();
	void FocusItems();
	void StyleCategories();
	void StyleItem(UWidget* Item, bool bFocused) const;
	void OpenChoicePopup(UTerSettingsChoiceButton* Owner);
	void CloseChoicePopup(int32 PickedIndex);
	void RequestReset(bool bAllCategories);
	void ShowRebindModal(bool bVisible, const FText& Error = FText());
	void ShowBrightnessPanel(bool bVisible);
	void HandleSliderInteraction(UTerStepSlider* Slider, bool bActive);
	void BeginRebind(FName MappingName, int32 MappingSlot, bool bLocked, UWidget* ReturnFocus);
	UFUNCTION()
	void CancelRebind();
	UFUNCTION()
	void HandleKeyHintConfirm();
	void EndRebindCapture();
	FReply CommitRebind(FKey NewKey);
	void UpdateRebindPrompt();
	void ShowConfirmation(bool bVisible);
	TArray<UTerStepSlider*> GetSliders() const;
	TArray<UTerSettingsChoiceButton*> GetChoices() const;
	UTerGameUserSettings* GetSettings() const;
	UEnhancedInputUserSettings* GetInputUserSettings() const;
	void HandleChoiceChanged(UTerSettingsChoiceButton* Choice) { ApplyChanges(); }
	void HandlePopupOptionPicked(int32 Index) { CloseChoicePopup(Index); }
	void HandleDiagramSelected(int32 BindingIndex);
	void HandleDiagramActivated(int32 BindingIndex);
	UFUNCTION() void OnLanguageTab() { SelectTab(TEXT("Language")); FocusItems(); }
	UFUNCTION() void OnGameplayTab() { SelectTab(TEXT("Gameplay")); FocusItems(); }
	UFUNCTION() void OnCameraTab() { SelectTab(TEXT("Camera")); FocusItems(); }
	UFUNCTION() void OnScreenTab() { SelectTab(TEXT("Screen")); FocusItems(); }
	UFUNCTION() void OnAudioTab() { SelectTab(TEXT("Audio")); FocusItems(); }
	UFUNCTION() void OnMiscTab() { SelectTab(TEXT("Misc")); FocusItems(); }
	UFUNCTION() void OnControlsTab() { SelectTab(TEXT("Controls")); FocusItems(); }
	UFUNCTION() void OnToggle(bool bChecked) { ApplyChanges(); }
	UFUNCTION() void OnSliderValue(float Value) { UpdateSliderLabels(); ApplyChanges(); }
	UFUNCTION() void OnBrightnessValue(float Value);
	UFUNCTION() void OnAudioOutputDevicesObtained(const TArray<FAudioOutputDeviceInfo>& AvailableDevices);
	UFUNCTION() void OnRebindRequested(UTerSettingsKeyBindButton* Button);
	UFUNCTION() void OnResetAllClicked() { RequestReset(true); }
	UFUNCTION() void OnResetCategoryClicked() { RequestReset(false); }
	UFUNCTION() void OnBackClicked() { HandleBackStep(); }
	UFUNCTION() void HandleResetDialogClosed(ETerUIDialogResult Result);
	UFUNCTION() void TickConfirmation();
	TArray<FIntPoint> Resolutions;
	TArray<FString> LanguageCultures;
	TArray<int32> MonitorIndices;
	TArray<FString> AudioOutputDeviceIds;
	FString SystemDefaultAudioDeviceId;
	TArray<TObjectPtr<UButton>> Tabs;
	FName CurrentTab = TEXT("Language");
	EFocusColumn FocusColumn = EFocusColumn::Categories;
	FTimerHandle ConfirmationTimer;
	FIntPoint PreviousResolution;
	EWindowMode::Type PreviousMode = EWindowMode::WindowedFullscreen;
	int32 PreviousMonitorIndex = INDEX_NONE;
	int32 LoadedMonitorOption = INDEX_NONE;
	int32 SecondsRemaining = 0;
	bool bRefreshing = false;
	bool bAwaitingConfirmation = false;
	bool bPendingResetAll = false;
	ECommonInputType CurrentInputType = ECommonInputType::MouseAndKeyboard;
	TArray<TObjectPtr<UWidget>> ScrollFocusWidgets;
	/** Key binding buttons per list row, for the Up/Down/Left/Right rules. */
	TArray<TArray<TWeakObjectPtr<UWidget>>> KeyBindingRows;
	TMap<FName, FTerKeyBindingRowWidgets> KeyBindingRowWidgets;
	TWeakObjectPtr<UTextBlock> KeyBindingsEmptyMessage;
	TWeakObjectPtr<UWidget> FocusedWidget;
	TWeakObjectPtr<UWidget> LastFocusedItem;
	bool bAwaitingRebind = false;
	FName RebindMappingName;
	int32 RebindSlot = 0;
	TWeakObjectPtr<UWidget> RebindReturnFocus;
	TSharedPtr<class IInputProcessor> RebindCaptureProcessor;
	/** Keys whose press was captured, so only their release is swallowed. */
	TSet<FKey> CapturedRebindKeys;
	UPROPERTY(Transient) TObjectPtr<UTerSettingsChoiceButton> PopupOwner;
	UPROPERTY(Transient) TArray<TObjectPtr<UTerSettingsPopupOption>> PopupOptions;
	UPROPERTY(Transient) TObjectPtr<UTerConfirmDialogWidget> ResetDialog;
};

/** Main menu: centered title and bottom menu strip, hosted by the TerUI Menu stack. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerMainMenuWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()
public:
	UTerMainMenuWidget(const FObjectInitializer& ObjectInitializer);
	UFUNCTION(BlueprintCallable, Category="Ter|FrontEnd") void OpenSettings();
	UPROPERTY(EditDefaultsOnly, Category="Ter|FrontEnd") TSubclassOf<UTerSettingsWidget> SettingsWidgetClass;
	UPROPERTY(EditDefaultsOnly, Category="Ter|FrontEnd") TObjectPtr<UTerUserFacingExperienceDefinition> StartExperience;
	/** UI-only test Experiences can start without travelling to another world. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|FrontEnd") bool bStartInCurrentLevel = false;
protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UOverlay> MenuRoot;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> MainContent;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> StartButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> SettingsButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ExitButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> MenuStatus;
private:
	UFUNCTION() void StartGame();
	UFUNCTION() void ExitGame();
	UFUNCTION() void HandleSettingsClosed();
	UPROPERTY(Transient) TObjectPtr<UTerSettingsWidget> SettingsPanel;
	TWeakObjectPtr<UTerUIManagerSubsystem> SettingsUIManager;
};
