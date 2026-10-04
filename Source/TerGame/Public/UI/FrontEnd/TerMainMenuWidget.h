#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "NativeGameplayTags.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerMainMenuWidget.generated.h"

class UButton;
class UCheckBox;
class UComboBoxString;
class UOverlay;
class USlider;
class UTextBlock;
class UWidgetSwitcher;
class UTerGameUserSettings;
class UTerUserFacingExperienceDefinition;
class UTerUIManagerSubsystem;

namespace TerFrontEndTags
{
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(StartInCurrentLevel);
}

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerSettingsClosed);

/** Designer-authored settings panel. Edits remain a draft until Apply is selected. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerSettingsWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()
public:
	UTerSettingsWidget(const FObjectInitializer& ObjectInitializer);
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
	UPROPERTY(BlueprintAssignable, Category="Ter|Settings")
	FTerSettingsClosed OnClosed;
protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual bool NativeOnHandleBackAction() override;

	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabScreen;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabAudio;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabControls;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabGameplay;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabAccessibility;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabCredits;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> TabProfile;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UWidgetSwitcher> SettingsPages;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> PageTitle;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> PlaceholderText;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UComboBoxString> WindowMode;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UComboBoxString> Resolution;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UComboBoxString> Quality;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UComboBoxString> FrameLimit;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UCheckBox> VSync;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<USlider> MasterVolume;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<USlider> MusicVolume;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<USlider> EffectsVolume;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<USlider> DialogueVolume;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> MasterValue;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> MusicValue;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> EffectsValue;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> DialogueValue;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ApplyButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ResetButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> BackButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ConfirmButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> RevertButton;
private:
	void LoadDraft();
	void UpdateVolumes();
	void MarkDirty();
	void ShowConfirmation(bool bVisible);
	UTerGameUserSettings* GetSettings() const;
	UFUNCTION() void OnScreen() { SelectTab(TEXT("Screen")); }
	UFUNCTION() void OnAudio() { SelectTab(TEXT("Audio")); }
	UFUNCTION() void OnControls() { SelectTab(TEXT("Controls")); }
	UFUNCTION() void OnGameplay() { SelectTab(TEXT("Gameplay")); }
	UFUNCTION() void OnAccessibility() { SelectTab(TEXT("Accessibility")); }
	UFUNCTION() void OnCredits() { SelectTab(TEXT("Credits")); }
	UFUNCTION() void OnProfile() { SelectTab(TEXT("Profile")); }
	UFUNCTION() void OnSelection(FString Value, ESelectInfo::Type SelectionType);
	UFUNCTION() void OnToggle(bool bChecked);
	UFUNCTION() void OnVolume(float Value);
	UFUNCTION() void ResetDraft();
	UFUNCTION() void TickConfirmation();
	TArray<FIntPoint> Resolutions;
	TArray<float> FrameLimits;
	TArray<TObjectPtr<UButton>> Tabs;
	FName CurrentTab = TEXT("Screen");
	FTimerHandle ConfirmationTimer;
	FIntPoint PreviousResolution;
	EWindowMode::Type PreviousMode = EWindowMode::WindowedFullscreen;
	int32 SecondsRemaining = 0;
	bool bRefreshing = false;
	bool bAwaitingConfirmation = false;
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
