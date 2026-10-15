#pragma once

#include "CoreMinimal.h"
#include "Components/Button.h"
#include "CommonInputBaseTypes.h"
#include "CommonInputTypeEnum.h"
#include "GameFramework/GameUserSettings.h"
#include "NativeGameplayTags.h"
#include "AudioMixerBlueprintLibrary.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerMainMenuWidget.generated.h"

class UCheckBox;
class UComboBoxString;
class UImage;
class UOverlay;
class UProgressBar;
class UScrollBox;
class UTextBlock;
class UTerControllerDiagramWidget;
class UTerKeyHintWidget;
class UTerStepSlider;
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
	UPROPERTY() TArray<FKey> ChordModifiers;
	UPROPERTY() bool bLocked = false;
	UPROPERTY(BlueprintAssignable) FTerRebindRequested OnRebindRequested;
private:
	UFUNCTION() void HandleClicked();
};

/** Designer-authored settings panel. Edits remain a draft until Apply is selected. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerSettingsWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()
public:
	UTerSettingsWidget(const FObjectInitializer& ObjectInitializer);
	/** Language, Gameplay, Camera, Screen, Audio, Misc, Controls. */
	UFUNCTION(BlueprintCallable, Category="Ter|Settings")
	void SelectTab(FName Tab);
	UFUNCTION(BlueprintCallable, Category="Ter|Settings")
	void ApplyChanges();
	UFUNCTION(BlueprintCallable, Category="Ter|Settings")
	void CloseSettings();
	UFUNCTION(BlueprintCallable, Category="Ter|Settings")
	void ConfirmDisplay();
	UFUNCTION(BlueprintCallable, Category="Ter|Settings")
	void RevertDisplay();
	/** One back step: rebind prompt, brightness panel, reset hold, display confirmation, then the panel itself. */
	bool HandleBackStep();
	/** True while any settings dropdown list is open. */
	bool IsAnyDropdownOpen() const;
	UPROPERTY(BlueprintAssignable, Category="Ter|Settings")
	FTerSettingsClosed OnClosed;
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

	// Category tabs are non-focusable in the Widget Blueprint; LB/RB (Q/E) or a mouse click switches them.
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabLanguage;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabGameplay;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabCamera;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabScreen;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabAudio;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabMisc;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabControls;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidgetSwitcher> SettingsPages;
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

	// Language
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UComboBoxString> Language;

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
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UComboBoxString> GraphicsMode;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UComboBoxString> WindowMode;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UComboBoxString> Resolution;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UComboBoxString> Monitor;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UCheckBox> VSync;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> WindowModeBounds;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> ResolutionBounds;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> MonitorBounds;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> VSyncBounds;

	// Audio
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> MusicVolume;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> EffectsVolume;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> DialogueVolume;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UComboBoxString> AudioOutput;

	// Controls
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> MouseSensitivity;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> GamepadSensitivity;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> GamepadDeadZone;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UCheckBox> VibrationEnabled;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerStepSlider> VibrationIntensity;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UVerticalBox> KeyBindingsList;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> KeyBindingsHeader;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> ControlsRightPanel;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> ControlsDeviceTitle;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> ControlsDetailTitle;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> ControlsDetailText;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerControllerDiagramWidget> ControllerDiagram;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> GamepadModifierLeft;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> GamepadModifierRight;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidget> RebindModal;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> RebindModalPrompt;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> RebindModalError;

	// Footer
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UProgressBar> ResetHoldProgress;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerKeyHintWidget> BackHint;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerKeyHintWidget> ResetHint;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerKeyHintWidget> ApplyHint;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerKeyHintWidget> TabPreviousHint;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerKeyHintWidget> TabNextHint;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ApplyButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ResetButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> BackButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ConfirmButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> RevertButton;
private:
	void LoadDraft();
	void LoadLanguageOptions();
	void LoadMonitorOptions();
	void RequestAudioOutputDevices();
	void ConfigureSliders();
	void UpdateSliderLabels();
	void BuildKeyBindingRows();
	void HandleInputMethodChanged(ECommonInputType NewInputType);
	void UpdateDevicePresentation();
	void UpdateControlDetails(const UTerSettingsKeyBindButton* Button);
	void EnsureFocusedControlVisible();
	TArray<UWidget*> GetFocusWidgetsForTab(FName Tab) const;
	void SelectAdjacentTab(int32 Direction);
	void ShowRebindModal(bool bVisible, const FText& Error = FText());
	void ShowBrightnessPanel(bool bVisible);
	void HandleSliderInteraction(UTerStepSlider* Slider, bool bActive);
	void CancelRebind();
	FReply CommitRebind(FKey BaseKey, const TArray<FKey>& Modifiers);
	void UpdateRebindPrompt();
	void RefreshRuntimeChordMappings() const;
	void MarkDirty();
	void ShowConfirmation(bool bVisible);
	TArray<UTerStepSlider*> GetSliders() const;
	TArray<UComboBoxString*> GetDropdowns() const;
	UTerGameUserSettings* GetSettings() const;
	UEnhancedInputUserSettings* GetInputUserSettings() const;
	UFUNCTION() void OnLanguageTab() { SelectTab(TEXT("Language")); }
	UFUNCTION() void OnGameplayTab() { SelectTab(TEXT("Gameplay")); }
	UFUNCTION() void OnCameraTab() { SelectTab(TEXT("Camera")); }
	UFUNCTION() void OnScreenTab() { SelectTab(TEXT("Screen")); }
	UFUNCTION() void OnAudioTab() { SelectTab(TEXT("Audio")); }
	UFUNCTION() void OnMiscTab() { SelectTab(TEXT("Misc")); }
	UFUNCTION() void OnControlsTab() { SelectTab(TEXT("Controls")); }
	UFUNCTION() void OnDisplaySelection(FString Value, ESelectInfo::Type SelectionType);
	UFUNCTION() void OnPlainSelection(FString Value, ESelectInfo::Type SelectionType);
	UFUNCTION() void OnGraphicsModeSelection(FString Value, ESelectInfo::Type SelectionType);
	UFUNCTION() void OnToggle(bool bChecked);
	UFUNCTION() void OnSliderValue(float Value);
	UFUNCTION() void OnBrightnessValue(float Value);
	UFUNCTION() void OnAudioOutputDevicesObtained(const TArray<FAudioOutputDeviceInfo>& AvailableDevices);
	UFUNCTION() void OnRebindRequested(UTerSettingsKeyBindButton* Button);
	UFUNCTION() void ResetDraft();
	UFUNCTION() void BeginResetHold();
	UFUNCTION() void CancelResetHold();
	UFUNCTION() void TickConfirmation();
	TArray<FIntPoint> Resolutions;
	TArray<FString> LanguageCultures;
	TArray<int32> MonitorIndices;
	TArray<FString> AudioOutputDeviceIds;
	FString SystemDefaultAudioDeviceId;
	TArray<TObjectPtr<UButton>> Tabs;
	FName CurrentTab = TEXT("Screen");
	FTimerHandle ConfirmationTimer;
	FIntPoint PreviousResolution;
	EWindowMode::Type PreviousMode = EWindowMode::WindowedFullscreen;
	int32 PreviousMonitorIndex = INDEX_NONE;
	int32 LoadedMonitorOption = INDEX_NONE;
	int32 SecondsRemaining = 0;
	bool bRefreshing = false;
	bool bAwaitingConfirmation = false;
	bool bResetHoldActive = false;
	double ResetHoldStartedAt = 0.0;
	static constexpr float ResetHoldDuration = 1.5f;
	ECommonInputType CurrentInputType = ECommonInputType::MouseAndKeyboard;
	TSharedPtr<class IInputProcessor> DropdownBackProcessor;
	TArray<TObjectPtr<UWidget>> ScrollFocusWidgets;
	TWeakObjectPtr<UWidget> LastFocusedScrollWidget;
	TWeakObjectPtr<UTerSettingsKeyBindButton> LastFocusedBindingButton;
	TArray<FKey> PendingChordModifiers;
	UPROPERTY(Transient) TObjectPtr<UTerSettingsKeyBindButton> AwaitingRebindButton;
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
