#include "UI/FrontEnd/TerMainMenuWidget.h"

#include "UI/FrontEnd/TerGameUserSettings.h"
#include "UI/FrontEnd/TerControllerDiagramWidget.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/FrontEnd/TerStepSlider.h"
#include "CommonInputSubsystem.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameModes/TerUserFacingExperienceDefinition.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericApplication.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetInternationalizationLibrary.h"
#include "NKMLocalizationSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "HAL/PlatformProperties.h"
#include "Player/TerPlayerController.h"
#include "TimerManager.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerMainMenuWidget)

#define LOCTEXT_NAMESPACE "Ter.FrontEnd"

namespace TerFrontEndTags
{
	UE_DEFINE_GAMEPLAY_TAG(StartInCurrentLevel, "Ter.UI.FrontEnd.StartInCurrentLevel");
}

UTerSettingsKeyBindButton::UTerSettingsKeyBindButton(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InitIsFocusable(true);
	OnClicked.AddDynamic(this, &ThisClass::HandleClicked);
}

void UTerSettingsKeyBindButton::HandleClicked()
{
	if (!bLocked)
	{
		OnRebindRequested.Broadcast(this);
	}
}

namespace
{
	const FLinearColor Accent(0.77f, 0.95f, 0.06f, 1.f);
	void StyleTab(UButton* Button, bool bSelected)
	{
		FButtonStyle Style = Button->GetStyle();
		Style.Normal.TintColor = bSelected ? Accent : FLinearColor(0.035f, 0.045f, 0.035f, 0.7f);
		Style.Hovered.TintColor = FLinearColor(0.44f, 0.53f, 0.12f, 1.f);
		Style.Pressed.TintColor = Accent;
		Button->SetStyle(Style);
		if (auto* Label = Cast<UTextBlock>(Button->GetContent())) { Label->SetColorAndOpacity(bSelected ? FLinearColor::Black : FLinearColor::White); }
	}
	FString ResolutionLabel(FIntPoint Point) { return FString::Printf(TEXT("%d x %d"), Point.X, Point.Y); }

	bool IsBackKey(const FKey& Key) { return Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right; }

	/** True when neither the widget nor any parent is collapsed or hidden. */
	bool IsEffectivelyVisible(const UWidget* Widget)
	{
		for (const UWidget* Current = Widget; Current; Current = Current->GetParent())
		{
			const ESlateVisibility Visibility = Current->GetVisibility();
			if (Visibility == ESlateVisibility::Collapsed || Visibility == ESlateVisibility::Hidden) { return false; }
		}
		return Widget != nullptr;
	}

	bool IsChordModifierKey(const FKey& Key, const bool bGamepad)
	{
		if (bGamepad)
		{
			return Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_RightShoulder;
		}
		return Key == EKeys::LeftControl || Key == EKeys::RightControl ||
			Key == EKeys::LeftAlt || Key == EKeys::RightAlt ||
			Key == EKeys::LeftShift || Key == EKeys::RightShift ||
			Key == EKeys::LeftCommand || Key == EKeys::RightCommand;
	}

	FText ChordDisplayText(const FKey& BaseKey, const TArray<FKey>& Modifiers)
	{
		TArray<FString> Parts;
		for (const FKey& Modifier : Modifiers) { Parts.Add(Modifier.GetDisplayName().ToString()); }
		if (BaseKey.IsValid()) { Parts.Add(BaseKey.GetDisplayName().ToString()); }
		return FText::FromString(FString::Join(Parts, TEXT(" + ")));
	}

	/**
	 * Slate dropdown lists live outside the settings widget's focus path, so B/Esc never reaches it while one is open.
	 * This preprocessor closes the open list instead, keeping the dropdown as its own back step.
	 */
	class FTerDropdownBackProcessor : public IInputProcessor
	{
	public:
		explicit FTerDropdownBackProcessor(UTerSettingsWidget* InOwner) : Owner(InOwner) {}
		virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
		{
			if (IsBackKey(InKeyEvent.GetKey()) && Owner.IsValid() && Owner->IsAnyDropdownOpen())
			{
				SlateApp.DismissAllMenus();
				return true;
			}
			return false;
		}
		virtual const TCHAR* GetDebugName() const override { return TEXT("TerSettingsDropdownBack"); }
	private:
		TWeakObjectPtr<UTerSettingsWidget> Owner;
	};
}

UTerSettingsWidget::UTerSettingsWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{ InputConfig = ETerUIWidgetInputMode::Menu; SetIsFocusable(true); }

const TArray<FName>& UTerSettingsWidget::GetTabNames()
{
	static const TArray<FName> Names{TEXT("Language"), TEXT("Gameplay"), TEXT("Camera"), TEXT("Screen"), TEXT("Audio"), TEXT("Misc"), TEXT("Controls")};
	return Names;
}

UTerGameUserSettings* UTerSettingsWidget::GetSettings() const
{ return Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings()); }

TArray<UTerStepSlider*> UTerSettingsWidget::GetSliders() const
{
	return {LookSpeedX, LookSpeedY, CameraDefaultDistance, CameraCombatDistance, CameraZoomSpeed, Brightness,
		MusicVolume, EffectsVolume, DialogueVolume, MouseSensitivity, GamepadSensitivity, GamepadDeadZone, VibrationIntensity};
}

TArray<UComboBoxString*> UTerSettingsWidget::GetDropdowns() const
{
	return {Language, GraphicsMode, WindowMode, Resolution, Monitor, AudioOutput};
}

bool UTerSettingsWidget::IsAnyDropdownOpen() const
{
	for (const UComboBoxString* Combo : GetDropdowns()) { if (Combo && Combo->IsOpen()) { return true; } }
	return false;
}

void UTerSettingsWidget::ConfigureSliders()
{
	const auto Configure = [](UTerStepSlider* Slider, float Min, float Max) { Slider->MinValue = Min; Slider->MaxValue = Max; Slider->NumSteps = 10; };
	for (UTerStepSlider* Slider : {MusicVolume.Get(), EffectsVolume.Get(), DialogueVolume.Get(), VibrationIntensity.Get()}) { Configure(Slider, 0.f, 1.f); }
	for (UTerStepSlider* Slider : {LookSpeedX.Get(), LookSpeedY.Get(), MouseSensitivity.Get(), GamepadSensitivity.Get()}) { Configure(Slider, 0.25f, 1.75f); }
	for (UTerStepSlider* Slider : {CameraDefaultDistance.Get(), CameraCombatDistance.Get(), CameraZoomSpeed.Get()}) { Configure(Slider, 0.5f, 1.5f); }
	Configure(Brightness, 1.7f, 2.7f);
	Configure(GamepadDeadZone, 0.f, 0.5f);
}

void UTerSettingsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	Tabs = {TabLanguage, TabGameplay, TabCamera, TabScreen, TabAudio, TabMisc, TabControls};
	TabLanguage->OnClicked.AddUniqueDynamic(this, &ThisClass::OnLanguageTab); TabGameplay->OnClicked.AddUniqueDynamic(this, &ThisClass::OnGameplayTab);
	TabCamera->OnClicked.AddUniqueDynamic(this, &ThisClass::OnCameraTab); TabScreen->OnClicked.AddUniqueDynamic(this, &ThisClass::OnScreenTab);
	TabAudio->OnClicked.AddUniqueDynamic(this, &ThisClass::OnAudioTab); TabMisc->OnClicked.AddUniqueDynamic(this, &ThisClass::OnMiscTab);
	TabControls->OnClicked.AddUniqueDynamic(this, &ThisClass::OnControlsTab);
	ApplyButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ApplyChanges); BackButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseSettings);
	ResetButton->OnPressed.AddUniqueDynamic(this, &ThisClass::BeginResetHold);
	ResetButton->OnReleased.AddUniqueDynamic(this, &ThisClass::CancelResetHold);
	ConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ConfirmDisplay);
	RevertButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RevertDisplay);
	for (auto* Combo : {WindowMode.Get(), Resolution.Get(), Monitor.Get()}) { Combo->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::OnDisplaySelection); }
	for (auto* Combo : {Language.Get(), AudioOutput.Get()}) { Combo->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::OnPlainSelection); }
	GraphicsMode->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::OnGraphicsModeSelection);
	for (auto* Toggle : {VSync.Get(), InvertLookX.Get(), InvertLookY.Get(), VibrationEnabled.Get()})
	{ Toggle->OnCheckStateChanged.AddUniqueDynamic(this, &ThisClass::OnToggle); }
	ConfigureSliders();
	for (UTerStepSlider* Slider : GetSliders())
	{
		if (Slider != Brightness) { Slider->OnValueChanged.AddUniqueDynamic(this, &ThisClass::OnSliderValue); }
	}
	Brightness->OnValueChanged.AddUniqueDynamic(this, &ThisClass::OnBrightnessValue);
	Brightness->OnInteractionChanged.AddUObject(this, &ThisClass::HandleSliderInteraction);
	BackHint->SetLabel(LOCTEXT("BackHint", "뒤로"));
	ResetHint->SetLabel(LOCTEXT("ResetHint", "길게 눌러 기본값"));
	ApplyHint->SetLabel(LOCTEXT("ApplyHint", "적용"));
	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (UCommonInputSubsystem* CommonInput = UCommonInputSubsystem::Get(LocalPlayer))
		{
			CurrentInputType = CommonInput->GetCurrentInputType();
			CommonInput->OnInputMethodChangedNative.AddUObject(this, &ThisClass::HandleInputMethodChanged);
		}
	}
	if (FSlateApplication::IsInitialized() && !DropdownBackProcessor.IsValid())
	{
		DropdownBackProcessor = MakeShared<FTerDropdownBackProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(DropdownBackProcessor);
	}
	ShowRebindModal(false);
	ShowBrightnessPanel(false);
	ResetHoldProgress->SetPercent(0.f);
	LoadDraft(); ShowConfirmation(false); SelectTab(TEXT("Screen")); UpdateDevicePresentation();
}

void UTerSettingsWidget::LoadLanguageOptions()
{
	LanguageCultures.Reset();
	Language->ClearOptions();
	FInternationalization& I18N = FInternationalization::Get();
	for (const FString& Culture : GetDefault<UNKMLocalizationSettings>()->SupportedCultures)
	{
		const FCulturePtr CulturePtr = I18N.GetCulture(Culture);
		LanguageCultures.Add(Culture);
		Language->AddOption(CulturePtr.IsValid() ? CulturePtr->GetNativeName() : Culture);
	}
	const FString Current = I18N.GetCurrentCulture()->GetName();
	int32 Selected = LanguageCultures.IndexOfByKey(Current);
	if (Selected == INDEX_NONE)
	{
		Selected = LanguageCultures.IndexOfByPredicate([&Current](const FString& Culture) { return Current.StartsWith(Culture); });
	}
	Language->SetSelectedIndex(FMath::Max(0, Selected));
}

void UTerSettingsWidget::LoadMonitorOptions()
{
	MonitorIndices.Reset();
	Monitor->ClearOptions();
	FDisplayMetrics Metrics;
	FDisplayMetrics::RebuildDisplayMetrics(Metrics);
	int32 PrimaryOption = 0;
	for (int32 Index = 0; Index < Metrics.MonitorInfo.Num(); ++Index)
	{
		const FMonitorInfo& Info = Metrics.MonitorInfo[Index];
		if (Info.bIsPrimary) { PrimaryOption = MonitorIndices.Num(); }
		MonitorIndices.Add(Index);
		Monitor->AddOption(FText::Format(Info.bIsPrimary ? LOCTEXT("PrimaryMonitorOption", "모니터 {0} ({1} x {2}, 주 모니터)") : LOCTEXT("MonitorOption", "모니터 {0} ({1} x {2})"),
			Index + 1, FText::AsNumber(Info.NativeWidth, &FNumberFormattingOptions::DefaultNoGrouping()),
			FText::AsNumber(Info.NativeHeight, &FNumberFormattingOptions::DefaultNoGrouping())).ToString());
	}
	const UTerGameUserSettings* Settings = GetSettings();
	const int32 Saved = Settings ? MonitorIndices.IndexOfByKey(Settings->MonitorIndex) : INDEX_NONE;
	LoadedMonitorOption = Saved != INDEX_NONE ? Saved : PrimaryOption;
	Monitor->SetSelectedIndex(LoadedMonitorOption);
}

void UTerSettingsWidget::RequestAudioOutputDevices()
{
	AudioOutputDeviceIds = {FString()};
	AudioOutput->ClearOptions();
	AudioOutput->AddOption(LOCTEXT("SystemDefaultAudio", "시스템 기본값").ToString());
	AudioOutput->SetSelectedIndex(0);
	FOnAudioOutputDevicesObtained Callback;
	Callback.BindUFunction(this, GET_FUNCTION_NAME_CHECKED(ThisClass, OnAudioOutputDevicesObtained));
	UAudioMixerBlueprintLibrary::GetAvailableAudioOutputDevices(this, Callback);
}

void UTerSettingsWidget::OnAudioOutputDevicesObtained(const TArray<FAudioOutputDeviceInfo>& AvailableDevices)
{
	TGuardValue<bool> RefreshGuard(bRefreshing, true);
	AudioOutputDeviceIds = {FString()};
	AudioOutput->ClearOptions();
	AudioOutput->AddOption(LOCTEXT("SystemDefaultAudio", "시스템 기본값").ToString());
	for (const FAudioOutputDeviceInfo& Device : AvailableDevices)
	{
		if (Device.bIsSystemDefault) { SystemDefaultAudioDeviceId = Device.DeviceId; }
		AudioOutputDeviceIds.Add(Device.DeviceId);
		AudioOutput->AddOption(Device.Name);
	}
	const UTerGameUserSettings* Settings = GetSettings();
	const int32 Saved = Settings && !Settings->AudioOutputDeviceId.IsEmpty() ? AudioOutputDeviceIds.IndexOfByKey(Settings->AudioOutputDeviceId) : 0;
	AudioOutput->SetSelectedIndex(FMath::Max(0, Saved));
}

void UTerSettingsWidget::LoadDraft()
{
	auto* Settings = GetSettings();
	if (!Settings) { StatusText->SetText(LOCTEXT("NoSettings", "Ter 사용자 설정 클래스를 확인하세요.")); ApplyButton->SetIsEnabled(false); return; }
	TGuardValue<bool> RefreshGuard(bRefreshing, true);
	LoadLanguageOptions();
	GraphicsMode->ClearOptions();
	for (const FText& Text : {LOCTEXT("LowPreset", "낮음"), LOCTEXT("MediumPreset", "중간"), LOCTEXT("HighPreset", "높음"), LOCTEXT("CustomPreset", "사용자 설정")})
	{ GraphicsMode->AddOption(Text.ToString()); }
	GraphicsMode->SetSelectedIndex(static_cast<int32>(Settings->GraphicsMode));
	WindowMode->ClearOptions();
	for (const FText& Text : {LOCTEXT("Fullscreen", "전체 화면"), LOCTEXT("Borderless", "테두리 없는 창"), LOCTEXT("Windowed", "창 모드")}) { WindowMode->AddOption(Text.ToString()); }
	WindowMode->SetSelectedIndex(static_cast<int32>(Settings->GetFullscreenMode()));
	Resolutions.Reset(); UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
	for (FIntPoint Size : {FIntPoint(1280, 720), FIntPoint(1600, 900), FIntPoint(1920, 1080), Settings->GetScreenResolution(), Settings->GetDesktopResolution()})
	{ if (Size.X > 0 && Size.Y > 0) { Resolutions.AddUnique(Size); } }
	Resolutions.Sort([](FIntPoint A, FIntPoint B) { return A.X == B.X ? A.Y < B.Y : A.X < B.X; });
	Resolution->ClearOptions(); for (FIntPoint Size : Resolutions) { Resolution->AddOption(ResolutionLabel(Size)); }
	Resolution->SetSelectedIndex(FMath::Max(0, Resolutions.IndexOfByKey(Settings->GetScreenResolution())));
	LoadMonitorOptions();
	VSync->SetIsChecked(Settings->IsVSyncEnabled());
	Brightness->SetValue(Settings->Brightness);
	MusicVolume->SetValue(Settings->MusicVolume); EffectsVolume->SetValue(Settings->EffectsVolume); DialogueVolume->SetValue(Settings->DialogueVolume);
	RequestAudioOutputDevices();
	LookSpeedX->SetValue(Settings->LookSpeedX); LookSpeedY->SetValue(Settings->LookSpeedY);
	CameraDefaultDistance->SetValue(Settings->CameraDefaultDistance); CameraCombatDistance->SetValue(Settings->CameraCombatDistance);
	CameraZoomSpeed->SetValue(Settings->CameraZoomSpeed);
	MouseSensitivity->SetValue(Settings->MouseSensitivity); GamepadSensitivity->SetValue(Settings->GamepadSensitivity);
	GamepadDeadZone->SetValue(Settings->GamepadDeadZone); VibrationIntensity->SetValue(Settings->VibrationIntensity);
	InvertLookX->SetIsChecked(Settings->bInvertLookX); InvertLookY->SetIsChecked(Settings->bInvertLookY);
	VibrationEnabled->SetIsChecked(Settings->bVibrationEnabled);
	const ESlateVisibility DesktopVisibility = FPlatformProperties::SupportsWindowedMode()
		? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	for (UWidget* Widget : {WindowModeBounds.Get(), ResolutionBounds.Get(), MonitorBounds.Get(), VSyncBounds.Get()})
	{ Widget->SetVisibility(DesktopVisibility); }
	if (GEngine) { GEngine->DisplayGamma = Settings->Brightness; }
	UpdateSliderLabels(); BuildKeyBindingRows();
	ApplyButton->SetIsEnabled(false); StatusText->SetText(FText());
}

void UTerSettingsWidget::SelectTab(FName Tab)
{
	const int32 Index = GetTabNames().IndexOfByKey(Tab); if (Index == INDEX_NONE) { return; }
	CurrentTab = Tab;
	UWidget* Page = Tab == TEXT("Language") ? LanguagePage.Get() : Tab == TEXT("Camera") ? CameraPage.Get() : Tab == TEXT("Screen") ? ScreenPage.Get()
		: Tab == TEXT("Audio") ? AudioPage.Get() : Tab == TEXT("Controls") ? ControlsPage.Get() : PlaceholderPage.Get();
	SettingsPages->SetActiveWidget(Page);
	for (int32 I = 0; I < Tabs.Num(); ++I) { StyleTab(Tabs[I], I == Index); }
	if (Tabs.IsValidIndex(Index)) { if (auto* Label = Cast<UTextBlock>(Tabs[Index]->GetContent())) { PageTitle->SetText(Label->GetText()); } }
	PlaceholderText->SetText(LOCTEXT("Placeholder", "아직 없음"));
	if (Tab != TEXT("Screen")) { ShowBrightnessPanel(false); }
	SettingsScroll->ScrollToStart();
	LastFocusedScrollWidget.Reset();
	if (Tab == TEXT("Controls")) { BuildKeyBindingRows(); }
	if (UWidget* FocusTarget = GetOwningPlayer() ? NativeGetDesiredFocusTarget() : nullptr) { FocusTarget->SetUserFocus(GetOwningPlayer()); }
}

void UTerSettingsWidget::UpdateSliderLabels()
{
	// Optional "<Slider>Value" (or legacy audio "<Name>Value") labels show the 0..10 step.
	static const TMap<FName, FName> LegacyLabels{{TEXT("MusicVolume"), TEXT("MusicValue")}, {TEXT("EffectsVolume"), TEXT("EffectsValue")},
		{TEXT("DialogueVolume"), TEXT("DialogueValue")}};
	for (UTerStepSlider* Slider : GetSliders())
	{
		const FName* Legacy = LegacyLabels.Find(Slider->GetFName());
		const FName LabelName = Legacy ? *Legacy : FName(*(Slider->GetName() + TEXT("Value")));
		if (UTextBlock* Label = Cast<UTextBlock>(WidgetTree->FindWidget(LabelName))) { Label->SetText(FText::AsNumber(Slider->GetStep())); }
	}
}

UEnhancedInputUserSettings* UTerSettingsWidget::GetInputUserSettings() const
{
	const ULocalPlayer* LocalPlayer = GetOwningPlayer() ? GetOwningPlayer()->GetLocalPlayer() : nullptr;
	const UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	return Subsystem ? Subsystem->GetUserSettings() : nullptr;
}

void UTerSettingsWidget::BuildKeyBindingRows()
{
	if (!KeyBindingsList || !WidgetTree) { return; }
	KeyBindingsList->ClearChildren();
	ScrollFocusWidgets = {MouseSensitivity, GamepadSensitivity, GamepadDeadZone, VibrationEnabled, VibrationIntensity};
	UTerGameUserSettings* Settings = GetSettings();
	UTerGameUserSettings::GetChordPlaceholderKey(false);
	UTerGameUserSettings::GetChordPlaceholderKey(true);
	UEnhancedInputUserSettings* UserSettings = GetInputUserSettings();
	if (UserSettings)
	{
		const UInputMappingContext* DefaultMappings = LoadObject<UInputMappingContext>(
			nullptr, TEXT("/Game/Ter/Input/IMC/IMC_PlayerDefault.IMC_PlayerDefault"));
		if (DefaultMappings) { UserSettings->RegisterInputMappingContext(DefaultMappings); }
	}
	const UEnhancedPlayerMappableKeyProfile* Profile = UserSettings ? UserSettings->GetActiveKeyProfile() : nullptr;
	if (!Profile)
	{
		UTextBlock* Empty = WidgetTree->ConstructWidget<UTextBlock>();
		Empty->SetText(LOCTEXT("NoMappings", "플레이어 입력 매핑을 불러오는 중입니다."));
		KeyBindingsList->AddChildToVerticalBox(Empty)->SetPadding(FMargin(0.f, 16.f));
		return;
	}

	const bool bGamepad = CurrentInputType == ECommonInputType::Gamepad;
	KeyBindingsHeader->SetText(bGamepad
		? LOCTEXT("GamepadBindingsHeader", "패드 액션     현재 버튼")
		: LOCTEXT("KeyboardBindingsHeader", "키 바인딩     주 입력                         보조 입력"));

	const auto FindChord = [Settings](const FPlayerKeyMapping& Mapping, const bool bForGamepad)
	{
		return Settings ? Settings->FindInputChordBinding(Mapping.GetMappingName(), static_cast<int32>(Mapping.GetSlot()), bForGamepad) : nullptr;
	};
	const auto ResolveKey = [&FindChord](const FPlayerKeyMapping& Mapping, const bool bForGamepad)
	{
		if (const FTerInputChordBinding* Chord = FindChord(Mapping, bForGamepad)) { return Chord->BaseKey; }
		return Mapping.GetCurrentKey().IsValid() ? Mapping.GetCurrentKey() : Mapping.GetDefaultKey();
	};

	TMap<FKey, int32> KeyUsage;
	for (const TPair<FName, FKeyMappingRow>& Row : Profile->GetPlayerMappingRows())
	{
		for (const FPlayerKeyMapping& Mapping : Row.Value.Mappings)
		{
			const FTerInputChordBinding* Chord = FindChord(Mapping, bGamepad);
			const FKey Key = ResolveKey(Mapping, bGamepad);
			if (Key.IsValid() && (Chord || Key.IsGamepadKey() == bGamepad)) { KeyUsage.FindOrAdd(Key)++; }
		}
	}

	struct FBindingRowView
	{
		FName MappingName;
		FText DisplayName;
		FText Category;
		TArray<const FPlayerKeyMapping*> Mappings;
		TSet<int32> UsedSlots;
	};
	TArray<FBindingRowView> Rows;
	for (const TPair<FName, FKeyMappingRow>& Pair : Profile->GetPlayerMappingRows())
	{
		FBindingRowView View;
		View.MappingName = Pair.Key;
		for (const FPlayerKeyMapping& Mapping : Pair.Value.Mappings)
		{
			View.UsedSlots.Add(static_cast<int32>(Mapping.GetSlot()));
			const FTerInputChordBinding* Chord = FindChord(Mapping, bGamepad);
			const FKey Key = ResolveKey(Mapping, bGamepad);
			if (Key.IsValid() && (Chord || Key.IsGamepadKey() == bGamepad))
			{
				View.Mappings.Add(&Mapping);
				if (View.DisplayName.IsEmpty()) { View.DisplayName = Mapping.GetDisplayName(); View.Category = Mapping.GetDisplayCategory(); }
			}
		}
		if (!View.Mappings.IsEmpty())
		{
			View.Mappings.Sort([](const FPlayerKeyMapping& A, const FPlayerKeyMapping& B)
			{ return static_cast<int32>(A.GetSlot()) < static_cast<int32>(B.GetSlot()); });
			Rows.Add(MoveTemp(View));
		}
	}
	Rows.Sort([](const FBindingRowView& A, const FBindingRowView& B)
	{
		const int32 CategoryOrder = A.Category.ToString().Compare(B.Category.ToString());
		return CategoryOrder == 0 ? A.DisplayName.ToString() < B.DisplayName.ToString() : CategoryOrder < 0;
	});

	FSlateFontInfo RowFont = PageTitle->GetFont(); RowFont.Size = 18;
	TMap<FKey, FText> DiagramLabels;
	TArray<TArray<TObjectPtr<UTerSettingsKeyBindButton>>> NavigationRows;
	const auto AddRow = [&](FName MappingName, const FText& DisplayName, const TArray<const FPlayerKeyMapping*>& Mappings,
		const TSet<int32>& UsedSlots, bool bLocked, const FText& LockedKeyLabel)
	{
		bool bWarning = !bLocked && (Mappings.IsEmpty() || !ResolveKey(*Mappings[0], bGamepad).IsValid());
		for (const FPlayerKeyMapping* Mapping : Mappings)
		{
			if (const int32* Count = KeyUsage.Find(ResolveKey(*Mapping, bGamepad)); Count && *Count > 1) { bWarning = true; }
		}
		UBorder* Highlight = WidgetTree->ConstructWidget<UBorder>();
		Highlight->SetBrushColor(bWarning ? FLinearColor(0.32f, 0.25f, 0.02f, 0.72f) : FLinearColor(0.025f, 0.03f, 0.028f, 0.72f));
		Highlight->SetPadding(FMargin(14.f, 4.f));
		USizeBox* Bounds = WidgetTree->ConstructWidget<USizeBox>(); Bounds->SetHeightOverride(68.f); Highlight->AddChild(Bounds);
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(); Bounds->AddChild(Row);
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(FText::Format(LOCTEXT("BindingRowLabel", "{0}{1}"), bWarning ? FText::FromString(TEXT("!  ")) : FText(),
			DisplayName.IsEmpty() ? FText::FromName(MappingName) : DisplayName));
		Label->SetFont(RowFont); Label->SetColorAndOpacity(bWarning ? FSlateColor(FLinearColor(1.f, 0.82f, 0.12f)) : FSlateColor(FLinearColor::White));
		UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(Label);
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); LabelSlot->SetVerticalAlignment(VAlign_Center);
		LabelSlot->SetPadding(FMargin(0.f, 0.f, 24.f, 0.f));

		TArray<const FPlayerKeyMapping*> VisibleMappings = Mappings;
		TArray<TObjectPtr<UTerSettingsKeyBindButton>> RowButtons;
		const int32 TargetSlots = bGamepad || bLocked ? 1 : 2;
		while (VisibleMappings.Num() < TargetSlots) { VisibleMappings.Add(nullptr); }
		for (int32 Column = 0; Column < TargetSlots; ++Column)
		{
			const FPlayerKeyMapping* Mapping = VisibleMappings[Column];
			int32 Slot = Mapping ? static_cast<int32>(Mapping->GetSlot()) : 0;
			if (!Mapping)
			{
				while (UsedSlots.Contains(Slot) && Slot < static_cast<int32>(EPlayerMappableKeySlot::Max)) { ++Slot; }
			}
			UTerSettingsKeyBindButton* Button = WidgetTree->ConstructWidget<UTerSettingsKeyBindButton>();
			Button->MappingName = MappingName; Button->MappingSlot = Slot; Button->ActionLabel = DisplayName; Button->bLocked = bLocked;
			const FTerInputChordBinding* Chord = Mapping ? FindChord(*Mapping, bGamepad) : nullptr;
			Button->CurrentKey = Mapping ? ResolveKey(*Mapping, bGamepad) : FKey();
			if (Chord) { Button->ChordModifiers = Chord->Modifiers; }
			Button->SetStyle(ApplyButton->GetStyle());
			Button->OnRebindRequested.AddUniqueDynamic(this, &ThisClass::OnRebindRequested);
			UTextBlock* KeyLabel = WidgetTree->ConstructWidget<UTextBlock>();
			const FText KeyText = bLocked ? LockedKeyLabel : Mapping && Button->CurrentKey.IsValid()
				? ChordDisplayText(Button->CurrentKey, Button->ChordModifiers) : LOCTEXT("UnassignedKey", "미할당");
			KeyLabel->SetText(bLocked ? FText::Format(LOCTEXT("LockedKey", "{0}  [잠금]"), KeyText) : KeyText);
			KeyLabel->SetFont(RowFont); KeyLabel->SetJustification(ETextJustify::Center); Button->AddChild(KeyLabel);
			Button->SetToolTipText(bLocked ? LOCTEXT("LockedBindingTip", "필수 조작은 변경할 수 없습니다.") : LOCTEXT("RebindTip", "선택하여 입력을 변경합니다."));
			USizeBox* ButtonBounds = WidgetTree->ConstructWidget<USizeBox>(); ButtonBounds->SetWidthOverride(bGamepad ? 220.f : 185.f); ButtonBounds->AddChild(Button);
			UHorizontalBoxSlot* ButtonSlot = Row->AddChildToHorizontalBox(ButtonBounds); ButtonSlot->SetVerticalAlignment(VAlign_Center);
			if (Column + 1 < TargetSlots) { ButtonSlot->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f)); }
			ScrollFocusWidgets.Add(Button);
			RowButtons.Add(Button);
		}
		KeyBindingsList->AddChildToVerticalBox(Highlight)->SetPadding(FMargin(0.f, 4.f));
		NavigationRows.Add(MoveTemp(RowButtons));
	};

	if (bGamepad)
	{
		AddRow(NAME_None, LOCTEXT("MoveLocked", "이동"), {}, {}, true, LOCTEXT("LeftStickGlyph", "L3 / LS"));
		AddRow(NAME_None, LOCTEXT("CameraLocked", "카메라"), {}, {}, true, LOCTEXT("RightStickGlyph", "R3 / RS"));
		DiagramLabels.Add(EKeys::Gamepad_LeftThumbstick, LOCTEXT("MoveLocked", "이동"));
		DiagramLabels.Add(EKeys::Gamepad_RightThumbstick, LOCTEXT("CameraLocked", "카메라"));
	}
	for (const FBindingRowView& View : Rows)
	{
		AddRow(View.MappingName, View.DisplayName, View.Mappings, View.UsedSlots, false, FText());
		if (bGamepad && !View.Mappings.IsEmpty())
		{
			// Leader-line label: action name, prefixed with its chord modifiers (e.g. "LB + 공격").
			const FPlayerKeyMapping& Mapping = *View.Mappings[0];
			const FKey Key = ResolveKey(Mapping, true);
			const FTerInputChordBinding* Chord = FindChord(Mapping, true);
			const FText Action = Chord ? FText::Format(LOCTEXT("ChordDiagramLabel", "{0} + {1}"), ChordDisplayText(FKey(), Chord->Modifiers), View.DisplayName)
				: View.DisplayName;
			FText& Existing = DiagramLabels.FindOrAdd(Key);
			Existing = Existing.IsEmpty() ? Action : FText::Format(LOCTEXT("JoinedDiagramLabel", "{0} / {1}"), Existing, Action);
		}
	}
	ControllerDiagram->SetKeyLabels(DiagramLabels);
	if (!NavigationRows.IsEmpty())
	{
		UWidget* EntryAnchor = bGamepad ? static_cast<UWidget*>(VibrationIntensity.Get()) : static_cast<UWidget*>(MouseSensitivity.Get());
		EntryAnchor->SetNavigationRuleExplicit(EUINavigation::Down, NavigationRows[0][0]);
		for (int32 RowIndex = 0; RowIndex < NavigationRows.Num(); ++RowIndex)
		{
			for (int32 Column = 0; Column < NavigationRows[RowIndex].Num(); ++Column)
			{
				UTerSettingsKeyBindButton* Button = NavigationRows[RowIndex][Column];
				UWidget* UpTarget = RowIndex == 0 ? EntryAnchor : NavigationRows[RowIndex - 1][FMath::Min(Column, NavigationRows[RowIndex - 1].Num() - 1)].Get();
				UWidget* DownTarget = RowIndex + 1 == NavigationRows.Num() ? static_cast<UWidget*>(ResetButton.Get())
					: NavigationRows[RowIndex + 1][FMath::Min(Column, NavigationRows[RowIndex + 1].Num() - 1)].Get();
				Button->SetNavigationRuleExplicit(EUINavigation::Up, UpTarget);
				Button->SetNavigationRuleExplicit(EUINavigation::Down, DownTarget);
				if (Column > 0) { Button->SetNavigationRuleExplicit(EUINavigation::Left, NavigationRows[RowIndex][Column - 1]); }
				if (Column + 1 < NavigationRows[RowIndex].Num()) { Button->SetNavigationRuleExplicit(EUINavigation::Right, NavigationRows[RowIndex][Column + 1]); }
			}
		}
		for (UButton* FooterButton : {BackButton.Get(), ResetButton.Get(), ApplyButton.Get()})
		{
			FooterButton->SetNavigationRuleExplicit(EUINavigation::Up, NavigationRows.Last()[0]);
		}
	}
}

void UTerSettingsWidget::HandleInputMethodChanged(ECommonInputType NewInputType)
{
	if (CurrentInputType == NewInputType) { return; }
	if (AwaitingRebindButton)
	{
		AwaitingRebindButton = nullptr;
		PendingChordModifiers.Reset();
		ShowRebindModal(false);
	}
	CurrentInputType = NewInputType;
	UpdateDevicePresentation();
	if (CurrentTab == TEXT("Controls"))
	{
		BuildKeyBindingRows();
		if (UWidget* FocusTarget = NativeGetDesiredFocusTarget()) { FocusTarget->SetUserFocus(GetOwningPlayer()); }
	}
}

void UTerSettingsWidget::UpdateDevicePresentation()
{
	const bool bGamepad = CurrentInputType == ECommonInputType::Gamepad;
	FString GamepadName;
	TerUIKeyIcons::GetInputType(GetOwningLocalPlayer(), &GamepadName);
	const bool bPlayStation = bGamepad && TerUIKeyIcons::IsPlayStationGamepad(GamepadName);
	const bool bNintendo = bGamepad && TerUIKeyIcons::IsNintendoGamepad(GamepadName);
	ControllerDiagram->SetControllerTexture(LoadObject<UTexture2D>(nullptr, bPlayStation
		? TEXT("/Game/Ter/UI/Foundation/Texture/Controller_Icon/PlayStation_Series/Default/controller_playstation5.controller_playstation5")
		: bNintendo ? TEXT("/Game/Ter/UI/Foundation/Texture/Controller_Icon/Nintendo_Switch/Default/controller_switch_pro.controller_switch_pro")
		: TEXT("/Game/Ter/UI/Foundation/Texture/Controller_Icon/Xbox_Series/Default/controller_xboxseries.controller_xboxseries")));
	ControlsDeviceTitle->SetText(bGamepad ? LOCTEXT("GamepadMode", "게임패드") : LOCTEXT("KeyboardMode", "키보드 & 마우스"));
	ControllerDiagram->SetVisibility(bGamepad ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	GamepadModifierLeft->SetVisibility(bGamepad ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	GamepadModifierRight->SetVisibility(bGamepad ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	GamepadModifierLeft->SetText(bPlayStation ? LOCTEXT("LeftModifierPS", "L1  조합 레이어")
		: bNintendo ? LOCTEXT("LeftModifierNintendo", "L  조합 레이어") : LOCTEXT("LeftModifierXbox", "LB  조합 레이어"));
	GamepadModifierRight->SetText(bPlayStation ? LOCTEXT("RightModifierPS", "R1  조합 레이어")
		: bNintendo ? LOCTEXT("RightModifierNintendo", "R  조합 레이어") : LOCTEXT("RightModifierXbox", "RB  조합 레이어"));
	if (UWidget* MouseBounds = WidgetTree->FindWidget(TEXT("MouseSensitivityBounds")))
	{ MouseBounds->SetVisibility(bGamepad ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible); }
	for (const FName Name : {FName(TEXT("GamepadSensitivityBounds")), FName(TEXT("GamepadDeadZoneBounds")),
		FName(TEXT("VibrationEnabledBounds")), FName(TEXT("VibrationIntensityBounds"))})
	{
		if (UWidget* Bounds = WidgetTree->FindWidget(Name))
		{ Bounds->SetVisibility(bGamepad ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed); }
	}
	ControlsDetailTitle->SetText(bGamepad ? LOCTEXT("GamepadOverviewTitle", "컨트롤러 매핑") : LOCTEXT("KeyboardOverviewTitle", "키 바인딩 안내"));
	ControlsDetailText->SetText(bGamepad
		? LOCTEXT("GamepadOverview", "좌측 액션을 선택해 버튼을 변경합니다. 이동과 카메라는 필수 고정 조작입니다.")
		: LOCTEXT("KeyboardOverview", "주 입력과 보조 입력 슬롯을 선택하면 중앙 입력 대기 창이 열립니다. 중복 또는 미할당 항목은 노란색으로 표시됩니다."));
}

void UTerSettingsWidget::UpdateControlDetails(const UTerSettingsKeyBindButton* Button)
{
	if (!Button) { return; }
	const FSlateColor InactiveModifier(FLinearColor(0.45f, 0.48f, 0.46f, 1.f));
	const FSlateColor ActiveModifier(Accent);
	GamepadModifierLeft->SetColorAndOpacity(Button->ChordModifiers.Contains(EKeys::Gamepad_LeftShoulder) ? ActiveModifier : InactiveModifier);
	GamepadModifierRight->SetColorAndOpacity(Button->ChordModifiers.Contains(EKeys::Gamepad_RightShoulder) ? ActiveModifier : InactiveModifier);
	ControlsDetailTitle->SetText(Button->ActionLabel.IsEmpty() ? LOCTEXT("BindingDetails", "키 바인딩") : Button->ActionLabel);
	if (Button->bLocked)
	{
		ControlsDetailText->SetText(LOCTEXT("LockedBindingDescription", "캐릭터의 핵심 축 조작입니다. 플레이 안정성을 위해 이 항목은 변경할 수 없습니다."));
		return;
	}
	const FString Name = Button->MappingName.ToString();
	FText Description = LOCTEXT("GenericBindingDescription", "이 동작에 사용할 입력을 변경합니다. 변경 사항은 즉시 입력 프로필에 저장됩니다.");
	if (Name.Contains(TEXT("Jump"))) { Description = LOCTEXT("JumpDescription", "점프 및 공중 동작에 사용하는 입력입니다."); }
	else if (Name.Contains(TEXT("Interact"))) { Description = LOCTEXT("InteractDescription", "오브젝트, NPC 및 상황별 상호작용에 사용하는 입력입니다."); }
	else if (Name.Contains(TEXT("Guard"))) { Description = LOCTEXT("GuardDescription", "방어 자세 및 방어 기반 액션에 사용하는 입력입니다."); }
	else if (Name.Contains(TEXT("Weapon"))) { Description = LOCTEXT("WeaponDescription", "장착 무기의 공격 또는 보조 공격에 사용하는 입력입니다."); }
	else if (Name.Contains(TEXT("Lock"))) { Description = LOCTEXT("LockDescription", "현재 전투 대상을 고정하거나 해제하는 입력입니다."); }
	else if (Name.Contains(TEXT("Scan"))) { Description = LOCTEXT("ScanDescription", "주변 탐색 및 스캔 기능을 실행하는 입력입니다."); }
	ControlsDetailText->SetText(Description);
}

TArray<UWidget*> UTerSettingsWidget::GetFocusWidgetsForTab(const FName Tab) const
{
	if (Tab == TEXT("Language")) { return {Language}; }
	if (Tab == TEXT("Camera")) { return {InvertLookX, InvertLookY, LookSpeedX, LookSpeedY, CameraDefaultDistance, CameraCombatDistance, CameraZoomSpeed}; }
	if (Tab == TEXT("Screen")) { return {Brightness, Resolution, WindowMode, Monitor, VSync, GraphicsMode}; }
	if (Tab == TEXT("Audio")) { return {MusicVolume, EffectsVolume, DialogueVolume, AudioOutput}; }
	if (Tab == TEXT("Controls")) { return TArray<UWidget*>(ScrollFocusWidgets); }
	return {};
}

void UTerSettingsWidget::EnsureFocusedControlVisible()
{
	if (!SettingsScroll || !GetOwningPlayer()) { return; }
	for (UWidget* Widget : GetFocusWidgetsForTab(CurrentTab))
	{
		if (Widget && Widget->HasUserFocus(GetOwningPlayer()))
		{
			if (LastFocusedScrollWidget.Get() != Widget)
			{
				LastFocusedScrollWidget = Widget;
				SettingsScroll->ScrollWidgetIntoView(Widget, true, EDescendantScrollDestination::IntoView, 24.f);
				if (UTerSettingsKeyBindButton* Binding = Cast<UTerSettingsKeyBindButton>(Widget))
				{
					LastFocusedBindingButton = Binding;
					UpdateControlDetails(Binding);
				}
			}
			return;
		}
	}
}

void UTerSettingsWidget::SelectAdjacentTab(int32 Direction)
{
	const TArray<FName>& Names = GetTabNames();
	const int32 CurrentIndex = FMath::Max(0, Names.IndexOfByKey(CurrentTab));
	SelectTab(Names[(CurrentIndex + Direction + Names.Num()) % Names.Num()]);
}

void UTerSettingsWidget::ShowRebindModal(bool bVisible, const FText& Error)
{
	RebindModal->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	RebindModalError->SetText(Error);
	RebindModalError->SetVisibility(Error.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UTerSettingsWidget::ShowBrightnessPanel(bool bVisible)
{
	BrightnessPanel->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void UTerSettingsWidget::HandleSliderInteraction(UTerStepSlider* Slider, bool bActive)
{
	if (Slider == Brightness) { ShowBrightnessPanel(bActive && CurrentTab == TEXT("Screen")); }
}

void UTerSettingsWidget::BeginResetHold()
{
	if (bAwaitingConfirmation || AwaitingRebindButton || bResetHoldActive) { return; }
	bResetHoldActive = true;
	ResetHoldStartedAt = FPlatformTime::Seconds();
	ResetHoldProgress->SetPercent(0.f);
	StatusText->SetText(LOCTEXT("ResetHoldStarted", "기본값 복원을 위해 계속 누르세요."));
}

void UTerSettingsWidget::CancelResetHold()
{
	if (!bResetHoldActive) { ResetHoldProgress->SetPercent(0.f); return; }
	bResetHoldActive = false;
	ResetHoldProgress->SetPercent(0.f);
	StatusText->SetText(LOCTEXT("ResetHoldCancelled", "기본값 복원을 취소했습니다."));
}

void UTerSettingsWidget::MarkDirty()
{
	if (bRefreshing || bAwaitingConfirmation) { return; }
	ApplyButton->SetIsEnabled(true); StatusText->SetText(LOCTEXT("Unsaved", "적용되지 않은 변경 사항이 있습니다."));
}
void UTerSettingsWidget::OnDisplaySelection(FString, ESelectInfo::Type) { MarkDirty(); }
void UTerSettingsWidget::OnPlainSelection(FString, ESelectInfo::Type) { MarkDirty(); }
void UTerSettingsWidget::OnGraphicsModeSelection(FString, ESelectInfo::Type)
{
	if (bRefreshing) { return; }
	ApplyButton->SetIsEnabled(true); StatusText->SetText(LOCTEXT("PresetDraft", "그래픽 프리셋을 선택했습니다. 적용하면 저장됩니다."));
}
void UTerSettingsWidget::OnToggle(bool) { MarkDirty(); }
void UTerSettingsWidget::OnSliderValue(float) { UpdateSliderLabels(); MarkDirty(); }
void UTerSettingsWidget::OnBrightnessValue(const float Value)
{
	// Live preview so the calibration icon can be judged; Close without Apply restores the saved gamma.
	if (GEngine) { GEngine->DisplayGamma = Value; }
	UpdateSliderLabels(); MarkDirty();
}

void UTerSettingsWidget::OnRebindRequested(UTerSettingsKeyBindButton* Button)
{
	if (!Button || Button->bLocked) { return; }
	AwaitingRebindButton = Button;
	PendingChordModifiers.Reset();
	UpdateRebindPrompt();
	ShowRebindModal(true);
	StatusText->SetText(LOCTEXT("AwaitingRebind", "입력 대기 중"));
	SetUserFocus(GetOwningPlayer());
}

void UTerSettingsWidget::CancelRebind()
{
	if (!AwaitingRebindButton) { return; }
	AwaitingRebindButton->SetUserFocus(GetOwningPlayer()); AwaitingRebindButton = nullptr;
	PendingChordModifiers.Reset();
	ShowRebindModal(false); StatusText->SetText(LOCTEXT("RebindCancelled", "키 변경을 취소했습니다."));
}

void UTerSettingsWidget::UpdateRebindPrompt()
{
	if (PendingChordModifiers.IsEmpty())
	{
		RebindModalPrompt->SetText(CurrentInputType == ECommonInputType::Gamepad
			? LOCTEXT("AwaitingGamepadRebind", "버튼을 누르세요 · LB/RB 조합 지원")
			: LOCTEXT("AwaitingKeyboardRebind", "키를 누르세요 · Ctrl/Alt/Shift 조합 지원"));
		return;
	}
	RebindModalPrompt->SetText(FText::Format(
		LOCTEXT("AwaitingChordBase", "{0} + 할당할 버튼을 누르세요"),
		ChordDisplayText(FKey(), PendingChordModifiers)));
}

void UTerSettingsWidget::RefreshRuntimeChordMappings() const
{
	if (ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()))
	{
		PlayerController->RefreshInputChordMappings();
	}
}

void UTerSettingsWidget::ResetDraft()
{
	if (bAwaitingConfirmation) { return; }
	TGuardValue<bool> RefreshGuard(bRefreshing, true);
	WindowMode->SetSelectedIndex(1); VSync->SetIsChecked(false);
	if (auto* Settings = GetSettings()) { const int32 Index = Resolutions.IndexOfByKey(Settings->GetDesktopResolution()); if (Index != INDEX_NONE) { Resolution->SetSelectedIndex(Index); } }
	GraphicsMode->SetSelectedIndex(static_cast<int32>(ETerGraphicsMode::High));
	AudioOutput->SetSelectedIndex(0);
	Brightness->SetValue(2.2f);
	for (auto* Slider : {MusicVolume.Get(), EffectsVolume.Get(), DialogueVolume.Get(), VibrationIntensity.Get()}) { Slider->SetValue(1.f); }
	for (auto* Slider : {LookSpeedX.Get(), LookSpeedY.Get(), CameraDefaultDistance.Get(), CameraCombatDistance.Get(), CameraZoomSpeed.Get(),
		MouseSensitivity.Get(), GamepadSensitivity.Get()}) { Slider->SetValue(1.f); }
	GamepadDeadZone->SetValue(0.15f);
	InvertLookX->SetIsChecked(false); InvertLookY->SetIsChecked(false); VibrationEnabled->SetIsChecked(true);
	if (GEngine) { GEngine->DisplayGamma = Brightness->GetValue(); }
	UpdateSliderLabels(); ApplyButton->SetIsEnabled(true); StatusText->SetText(LOCTEXT("ResetDraft", "기본값을 선택했습니다. 적용하면 저장됩니다."));
}

void UTerSettingsWidget::ApplyChanges()
{
	auto* Settings = GetSettings();
	if (!Settings || bAwaitingConfirmation || !Resolutions.IsValidIndex(Resolution->GetSelectedIndex())) { return; }
	PreviousResolution = Settings->GetScreenResolution(); PreviousMode = Settings->GetFullscreenMode(); PreviousMonitorIndex = Settings->MonitorIndex;
	Settings->SetScreenResolution(Resolutions[Resolution->GetSelectedIndex()]); Settings->SetFullscreenMode(static_cast<EWindowMode::Type>(WindowMode->GetSelectedIndex()));
	// Only an explicit monitor choice is stored; the unset default keeps the OS placement.
	if (Monitor->GetSelectedIndex() != LoadedMonitorOption && MonitorIndices.IsValidIndex(Monitor->GetSelectedIndex()))
	{
		Settings->MonitorIndex = MonitorIndices[Monitor->GetSelectedIndex()];
	}
	const bool bMonitorChanged = PreviousMonitorIndex != Settings->MonitorIndex;
	const bool bDisplayChanged = PreviousResolution != Settings->GetScreenResolution() || PreviousMode != Settings->GetFullscreenMode() || bMonitorChanged;
	const ETerGraphicsMode SelectedMode = static_cast<ETerGraphicsMode>(GraphicsMode->GetSelectedIndex());
	if (SelectedMode != ETerGraphicsMode::Custom) { Settings->ApplyGraphicsMode(SelectedMode); } else { Settings->GraphicsMode = SelectedMode; }
	Settings->SetVSyncEnabled(VSync->IsChecked());

	// Only sliders the player moved overwrite their setting, so unaligned saved values are not snapped to a step.
	const auto Commit = [](const UTerStepSlider* Slider, float& Target) { if (Slider->ValueToStep(Target) != Slider->GetStep()) { Target = Slider->GetValue(); } };
	Commit(Brightness, Settings->Brightness);
	Commit(MusicVolume, Settings->MusicVolume); Commit(EffectsVolume, Settings->EffectsVolume); Commit(DialogueVolume, Settings->DialogueVolume);
	Commit(LookSpeedX, Settings->LookSpeedX); Commit(LookSpeedY, Settings->LookSpeedY);
	Commit(CameraDefaultDistance, Settings->CameraDefaultDistance); Commit(CameraCombatDistance, Settings->CameraCombatDistance);
	Commit(CameraZoomSpeed, Settings->CameraZoomSpeed);
	Commit(MouseSensitivity, Settings->MouseSensitivity); Commit(GamepadSensitivity, Settings->GamepadSensitivity);
	Commit(GamepadDeadZone, Settings->GamepadDeadZone); Commit(VibrationIntensity, Settings->VibrationIntensity);
	Settings->bInvertLookX = InvertLookX->IsChecked(); Settings->bInvertLookY = InvertLookY->IsChecked();
	Settings->bVibrationEnabled = VibrationEnabled->IsChecked(); Settings->SanitizeInputSettings(); Settings->SanitizeCameraSettings();

	const FString PreviousAudioDevice = Settings->AudioOutputDeviceId;
	Settings->AudioOutputDeviceId = AudioOutputDeviceIds.IsValidIndex(AudioOutput->GetSelectedIndex()) ? AudioOutputDeviceIds[AudioOutput->GetSelectedIndex()] : FString();
	if (Settings->AudioOutputDeviceId != PreviousAudioDevice)
	{
		if (Settings->AudioOutputDeviceId.IsEmpty() && !SystemDefaultAudioDeviceId.IsEmpty())
		{
			UAudioMixerBlueprintLibrary::SwapAudioOutputDevice(this, SystemDefaultAudioDeviceId, FOnCompletedDeviceSwap());
		}
		else { Settings->ApplyAudioOutputDevice(GetWorld()); }
	}
	if (LanguageCultures.IsValidIndex(Language->GetSelectedIndex())
		&& !FInternationalization::Get().GetCurrentCulture()->GetName().StartsWith(LanguageCultures[Language->GetSelectedIndex()]))
	{
		UKismetInternationalizationLibrary::SetCurrentCulture(LanguageCultures[Language->GetSelectedIndex()], true);
	}

	Settings->ApplyNonResolutionSettings(); Settings->ApplyAudioSettings(GetWorld());
	const bool bPIE = GetWorld() && GetWorld()->WorldType == EWorldType::PIE;
	if (!bPIE)
	{
		if (bMonitorChanged) { Settings->ApplyMonitorSelection(); }
		Settings->ApplyResolutionSettings(false);
	}
	// Persist only confirmed display values until the user accepts the new mode.
	// A crash or forced close during confirmation must not retain an unusable resolution.
	if (bDisplayChanged && !bPIE)
	{
		const FIntPoint RequestedResolution = Settings->GetScreenResolution(); const auto RequestedMode = Settings->GetFullscreenMode();
		const int32 RequestedMonitor = Settings->MonitorIndex;
		Settings->SetScreenResolution(PreviousResolution); Settings->SetFullscreenMode(PreviousMode); Settings->MonitorIndex = PreviousMonitorIndex; Settings->SaveSettings();
		Settings->SetScreenResolution(RequestedResolution); Settings->SetFullscreenMode(RequestedMode); Settings->MonitorIndex = RequestedMonitor;
	}
	else { Settings->SaveSettings(); }
	ApplyButton->SetIsEnabled(false);
	if (bDisplayChanged && !bPIE)
	{
		SecondsRemaining = 15; ShowConfirmation(true);
		StatusText->SetText(LOCTEXT("ConfirmDisplay", "화면 변경을 유지할까요? 15초 후 자동으로 되돌립니다."));
		GetWorld()->GetTimerManager().SetTimer(ConfirmationTimer, this, &ThisClass::TickConfirmation, 1.f, true);
		ConfirmButton->SetUserFocus(GetOwningPlayer());
	}
	else
	{
		if (!bPIE) { Settings->ConfirmVideoMode(); Settings->SaveSettings(); }
		StatusText->SetText(bPIE && bDisplayChanged ? LOCTEXT("PIEDisplay", "저장했습니다. 해상도·창 모드·모니터는 독립 실행 게임에서 적용됩니다.") : LOCTEXT("Saved", "설정을 적용하고 저장했습니다."));
	}
}

void UTerSettingsWidget::ShowConfirmation(bool bVisible)
{
	bAwaitingConfirmation = bVisible;
	ConfirmButton->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	RevertButton->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (auto* Bounds = ConfirmButton->GetParent()) { Bounds->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed); }
	if (auto* Bounds = RevertButton->GetParent()) { Bounds->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed); }
	SettingsPages->SetIsEnabled(!bVisible); ResetButton->SetIsEnabled(!bVisible);
}
void UTerSettingsWidget::TickConfirmation()
{
	if (--SecondsRemaining <= 0) { RevertDisplay(); return; }
	StatusText->SetText(FText::Format(LOCTEXT("DisplayCountdown", "화면 변경을 유지할까요? {0}초 후 되돌립니다."), SecondsRemaining));
}
void UTerSettingsWidget::ConfirmDisplay()
{
	if (!bAwaitingConfirmation) { return; }
	GetWorld()->GetTimerManager().ClearTimer(ConfirmationTimer); ShowConfirmation(false);
	if (auto* Settings = GetSettings()) { Settings->ConfirmVideoMode(); Settings->SaveSettings(); }
	StatusText->SetText(LOCTEXT("DisplayConfirmed", "화면 설정을 저장했습니다."));
}
void UTerSettingsWidget::RevertDisplay()
{
	if (!bAwaitingConfirmation) { return; }
	GetWorld()->GetTimerManager().ClearTimer(ConfirmationTimer); ShowConfirmation(false);
	if (auto* Settings = GetSettings())
	{
		const bool bMonitorChanged = Settings->MonitorIndex != PreviousMonitorIndex;
		Settings->SetScreenResolution(PreviousResolution); Settings->SetFullscreenMode(PreviousMode); Settings->MonitorIndex = PreviousMonitorIndex;
		if (bMonitorChanged) { Settings->ApplyMonitorSelection(); }
		Settings->ApplyResolutionSettings(false); Settings->ConfirmVideoMode(); Settings->SaveSettings();
	}
	LoadDraft(); StatusText->SetText(LOCTEXT("DisplayReverted", "이전 화면 설정으로 되돌렸습니다."));
}
void UTerSettingsWidget::CloseSettings()
{
	RevertDisplay();
	// Brightness is previewed live; restore the saved value when the draft is discarded.
	if (const UTerGameUserSettings* Settings = GetSettings(); Settings && GEngine) { GEngine->DisplayGamma = Settings->Brightness; }
	DeactivateWidget(); OnClosed.Broadcast();
}
void UTerSettingsWidget::NativeDestruct()
{
	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (UCommonInputSubsystem* CommonInput = UCommonInputSubsystem::Get(LocalPlayer))
		{ CommonInput->OnInputMethodChangedNative.RemoveAll(this); }
	}
	if (DropdownBackProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(DropdownBackProcessor);
	}
	DropdownBackProcessor.Reset();
	Brightness->OnInteractionChanged.RemoveAll(this);
	AwaitingRebindButton = nullptr; PendingChordModifiers.Reset(); bResetHoldActive = false; RevertDisplay(); Super::NativeDestruct();
}
void UTerSettingsWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	EnsureFocusedControlVisible();
	if (!bResetHoldActive) { return; }
	const float Progress = FMath::Clamp(static_cast<float>((FPlatformTime::Seconds() - ResetHoldStartedAt) / ResetHoldDuration), 0.f, 1.f);
	ResetHoldProgress->SetPercent(Progress);
	if (Progress < 1.f) { return; }
	bResetHoldActive = false;
	ResetDraft();
	if (UEnhancedInputUserSettings* UserSettings = GetInputUserSettings())
	{
		FGameplayTagContainer FailureReason;
		UserSettings->ResetKeyProfileIdToDefault(UserSettings->GetActiveKeyProfileId(), FailureReason);
		UserSettings->ApplySettings(); UserSettings->SaveSettings();
	}
	if (UTerGameUserSettings* Settings = GetSettings())
	{
		Settings->ClearInputChordBindings();
		Settings->SaveSettings();
	}
	RefreshRuntimeChordMappings();
	BuildKeyBindingRows();
	StatusText->SetText(LOCTEXT("ResetHoldComplete", "설정과 키 바인딩을 기본값으로 복원했습니다. 적용하면 저장됩니다."));
}
UWidget* UTerSettingsWidget::NativeGetDesiredFocusTarget() const
{
	for (UWidget* Widget : GetFocusWidgetsForTab(CurrentTab))
	{ if (IsEffectivelyVisible(Widget)) { return Widget; } }
	// Placeholder pages have no rows; keep focus inside the panel on the footer.
	return BackButton;
}
bool UTerSettingsWidget::HandleBackStep()
{
	if (AwaitingRebindButton) { CancelRebind(); return true; }
	if (bAwaitingConfirmation) { RevertDisplay(); return true; }
	if (bResetHoldActive) { CancelResetHold(); return true; }
	CloseSettings(); return true;
}
bool UTerSettingsWidget::NativeOnHandleBackAction()
{
	return HandleBackStep();
}
FReply UTerSettingsWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (!AwaitingRebindButton) { return Super::NativeOnPreviewKeyDown(Geometry, Event); }
	const FKey NewKey = Event.GetKey();
	if (IsBackKey(NewKey)) { CancelRebind(); return FReply::Handled(); }
	if (!NewKey.IsValid() || NewKey.IsAxis1D() || NewKey.IsAxis2D() || NewKey.IsAxis3D()) { return FReply::Handled(); }
	const bool bExpectedGamepad = CurrentInputType == ECommonInputType::Gamepad;
	if (NewKey.IsGamepadKey() != bExpectedGamepad)
	{
		ShowRebindModal(true, bExpectedGamepad ? LOCTEXT("NeedGamepadKey", "게임패드 버튼을 입력하세요.") : LOCTEXT("NeedKeyboardKey", "키보드 또는 마우스 입력을 사용하세요."));
		return FReply::Handled();
	}
	if (IsChordModifierKey(NewKey, bExpectedGamepad))
	{
		PendingChordModifiers.AddUnique(NewKey);
		UpdateRebindPrompt();
		return FReply::Handled();
	}
	if (!bExpectedGamepad)
	{
		if (Event.IsControlDown() && !PendingChordModifiers.Contains(EKeys::LeftControl) && !PendingChordModifiers.Contains(EKeys::RightControl))
		{ PendingChordModifiers.Add(EKeys::LeftControl); }
		if (Event.IsAltDown() && !PendingChordModifiers.Contains(EKeys::LeftAlt) && !PendingChordModifiers.Contains(EKeys::RightAlt))
		{ PendingChordModifiers.Add(EKeys::LeftAlt); }
		if (Event.IsShiftDown() && !PendingChordModifiers.Contains(EKeys::LeftShift) && !PendingChordModifiers.Contains(EKeys::RightShift))
		{ PendingChordModifiers.Add(EKeys::LeftShift); }
		if (Event.IsCommandDown() && !PendingChordModifiers.Contains(EKeys::LeftCommand) && !PendingChordModifiers.Contains(EKeys::RightCommand))
		{ PendingChordModifiers.Add(EKeys::LeftCommand); }
	}
	return CommitRebind(NewKey, PendingChordModifiers);
}

FReply UTerSettingsWidget::CommitRebind(const FKey BaseKey, const TArray<FKey>& Modifiers)
{
	if (!AwaitingRebindButton) { return FReply::Handled(); }
	const bool bGamepad = CurrentInputType == ECommonInputType::Gamepad;
	UEnhancedInputUserSettings* UserSettings = GetInputUserSettings();
	const UEnhancedPlayerMappableKeyProfile* Profile = UserSettings ? UserSettings->GetActiveKeyProfile() : nullptr;
	UTerGameUserSettings* Settings = GetSettings();
	if (!Profile || !Settings)
	{
		ShowRebindModal(true, LOCTEXT("RebindProfileMissing", "입력 프로필을 불러올 수 없습니다."));
		return FReply::Handled();
	}
	for (const TPair<FName, FKeyMappingRow>& Row : Profile->GetPlayerMappingRows())
	{
		for (const FPlayerKeyMapping& Mapping : Row.Value.Mappings)
		{
			if (Mapping.GetMappingName() == AwaitingRebindButton->MappingName &&
				static_cast<int32>(Mapping.GetSlot()) == AwaitingRebindButton->MappingSlot) { continue; }
			const FTerInputChordBinding* ExistingChord = Settings->FindInputChordBinding(
				Mapping.GetMappingName(), static_cast<int32>(Mapping.GetSlot()), bGamepad);
			const FKey ExistingKey = ExistingChord ? ExistingChord->BaseKey
				: (Mapping.GetCurrentKey().IsValid() ? Mapping.GetCurrentKey() : Mapping.GetDefaultKey());
			if (ExistingKey.IsValid() && ExistingKey.IsGamepadKey() == bGamepad && ExistingKey == BaseKey)
			{
				const FText Error = FText::Format(LOCTEXT("RebindConflict", "{0} 입력은 이미 다른 슬롯에 사용 중입니다."), BaseKey.GetDisplayName());
				ShowRebindModal(true, Error); StatusText->SetText(Error);
				return FReply::Handled();
			}
		}
	}
	FMapPlayerKeyArgs Args; Args.MappingName = AwaitingRebindButton->MappingName;
	Args.Slot = static_cast<EPlayerMappableKeySlot>(AwaitingRebindButton->MappingSlot);
	Args.NewKey = Modifiers.IsEmpty() ? BaseKey : UTerGameUserSettings::GetChordPlaceholderKey(bGamepad);
	Args.bCreateMatchingSlotIfNeeded = true;
	FGameplayTagContainer FailureReason; UserSettings->MapPlayerKey(Args, FailureReason);
	if (!FailureReason.IsEmpty())
	{
		ShowRebindModal(true, LOCTEXT("RebindFailed", "이 입력으로 변경할 수 없습니다."));
		StatusText->SetText(LOCTEXT("RebindFailed", "이 입력으로 변경할 수 없습니다.")); return FReply::Handled();
	}
	if (Modifiers.IsEmpty())
	{
		Settings->RemoveInputChordBinding(Args.MappingName, static_cast<int32>(Args.Slot), bGamepad);
	}
	else
	{
		Settings->SetInputChordBinding(Args.MappingName, static_cast<int32>(Args.Slot), bGamepad, BaseKey, Modifiers);
	}
	UserSettings->ApplySettings(); UserSettings->SaveSettings(); Settings->SaveSettings();
	AwaitingRebindButton = nullptr; PendingChordModifiers.Reset();
	RefreshRuntimeChordMappings();
	ShowRebindModal(false); BuildKeyBindingRows();
	for (UWidget* Widget : ScrollFocusWidgets)
	{
		if (UTerSettingsKeyBindButton* Binding = Cast<UTerSettingsKeyBindButton>(Widget);
			Binding && Binding->MappingName == Args.MappingName && Binding->MappingSlot == static_cast<int32>(Args.Slot))
		{ Binding->SetUserFocus(GetOwningPlayer()); break; }
	}
	StatusText->SetText(LOCTEXT("RebindSaved", "키 설정을 변경하고 저장했습니다."));
	return FReply::Handled();
}
FReply UTerSettingsWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Q || Key == EKeys::Gamepad_LeftShoulder) { SelectAdjacentTab(-1); return FReply::Handled(); }
	if (Key == EKeys::E || Key == EKeys::Gamepad_RightShoulder) { SelectAdjacentTab(1); return FReply::Handled(); }
	if (Key == EKeys::R || Key == EKeys::Gamepad_FaceButton_Top) { BeginResetHold(); return FReply::Handled(); }
	if (IsBackKey(Key)) { HandleBackStep(); return FReply::Handled(); }
	if (Key == EKeys::Gamepad_Special_Right)
	{
		if (ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()); PlayerController && PlayerController->IsPauseMenuOpen())
		{
			PlayerController->ClosePauseMenu();
			return FReply::Handled();
		}
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}
FReply UTerSettingsWidget::NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (AwaitingRebindButton && PendingChordModifiers.Contains(Key))
	{
		if (PendingChordModifiers.Num() == 1) { return CommitRebind(Key, {}); }
		PendingChordModifiers.Remove(Key); UpdateRebindPrompt(); return FReply::Handled();
	}
	if (Key == EKeys::R || Key == EKeys::Gamepad_FaceButton_Top) { CancelResetHold(); return FReply::Handled(); }
	return Super::NativeOnKeyUp(Geometry, Event);
}

UTerMainMenuWidget::UTerMainMenuWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{ InputConfig = ETerUIWidgetInputMode::Menu; SetIsFocusable(true); }
void UTerMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	StartButton->OnClicked.AddUniqueDynamic(this, &ThisClass::StartGame); SettingsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenSettings);
	ExitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ExitGame);
}
UWidget* UTerMainMenuWidget::NativeGetDesiredFocusTarget() const { return StartButton; }
void UTerMainMenuWidget::OpenSettings()
{
	if (!SettingsWidgetClass || SettingsPanel) { return; }
	auto* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!Manager || !Manager->IsPolicyInitialized())
	{ MenuStatus->SetText(LOCTEXT("NoUIPolicy", "Experience UI가 준비되지 않았습니다.")); return; }
	SettingsPanel = Cast<UTerSettingsWidget>(Manager->PushWidget(UITags::UI_Layer_Menu, SettingsWidgetClass));
	if (!SettingsPanel) { return; }
	SettingsUIManager = Manager;
	SettingsPanel->OnClosed.AddUniqueDynamic(this, &ThisClass::HandleSettingsClosed);
}
void UTerMainMenuWidget::HandleSettingsClosed()
{
	if (SettingsPanel) { SettingsPanel->OnClosed.RemoveDynamic(this, &ThisClass::HandleSettingsClosed); SettingsPanel = nullptr; }
	SettingsUIManager.Reset();
}
void UTerMainMenuWidget::NativeDestruct()
{
	if (SettingsPanel)
	{
		SettingsPanel->OnClosed.RemoveDynamic(this, &ThisClass::HandleSettingsClosed);
		SettingsPanel->CloseSettings();
		if (SettingsUIManager.IsValid()) { SettingsUIManager->RemoveWidget(UITags::UI_Layer_Menu, SettingsPanel); }
		SettingsPanel = nullptr;
	}
	SettingsUIManager.Reset();
	Super::NativeDestruct();
}
void UTerMainMenuWidget::StartGame()
{
	if (bStartInCurrentLevel)
	{
		DeactivateWidget();
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerFrontEndTags::StartInCurrentLevel, FGameplayTagContainer());
		return;
	}
	if (!StartExperience) { MenuStatus->SetText(LOCTEXT("NoExperience", "시작 Experience가 설정되지 않았습니다.")); return; }
	FSoftObjectPath Map = UAssetManager::Get().GetPrimaryAssetPath(StartExperience->MapID);
	if (Map.IsNull() && StartExperience->MapID.PrimaryAssetName.ToString().StartsWith(TEXT("/Game/"))) { Map = FSoftObjectPath(StartExperience->MapID.PrimaryAssetName.ToString()); }
	if (Map.IsNull()) { MenuStatus->SetText(LOCTEXT("NoMap", "시작 Experience의 맵을 찾지 못했습니다.")); return; }
	FString Options = TEXT("Experience=") + StartExperience->ExperienceID.PrimaryAssetName.ToString();
	for (const auto& Pair : StartExperience->ExtraArgs) { Options += TEXT("?") + Pair.Key + TEXT("=") + Pair.Value; }
	StartButton->SetIsEnabled(false);
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TSoftObjectPtr<UWorld>(Map), true, Options);
}
void UTerMainMenuWidget::ExitGame()
{ UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false); }

#undef LOCTEXT_NAMESPACE
