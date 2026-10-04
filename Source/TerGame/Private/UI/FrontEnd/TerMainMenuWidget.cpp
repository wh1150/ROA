#include "UI/FrontEnd/TerMainMenuWidget.h"

#include "UI/FrontEnd/TerGameUserSettings.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/Overlay.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameModes/TerUserFacingExperienceDefinition.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "TimerManager.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerMainMenuWidget)

#define LOCTEXT_NAMESPACE "Ter.FrontEnd"

namespace TerFrontEndTags
{
	UE_DEFINE_GAMEPLAY_TAG(StartInCurrentLevel, "Ter.UI.FrontEnd.StartInCurrentLevel");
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
}

UTerSettingsWidget::UTerSettingsWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{ InputConfig = ETerUIWidgetInputMode::Menu; SetIsFocusable(true); }

UTerGameUserSettings* UTerSettingsWidget::GetSettings() const
{ return Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings()); }

void UTerSettingsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	Tabs = {TabScreen, TabAudio, TabControls, TabGameplay, TabAccessibility, TabCredits, TabProfile};
	TabScreen->OnClicked.AddUniqueDynamic(this, &ThisClass::OnScreen); TabAudio->OnClicked.AddUniqueDynamic(this, &ThisClass::OnAudio);
	TabControls->OnClicked.AddUniqueDynamic(this, &ThisClass::OnControls); TabGameplay->OnClicked.AddUniqueDynamic(this, &ThisClass::OnGameplay);
	TabAccessibility->OnClicked.AddUniqueDynamic(this, &ThisClass::OnAccessibility); TabCredits->OnClicked.AddUniqueDynamic(this, &ThisClass::OnCredits);
	TabProfile->OnClicked.AddUniqueDynamic(this, &ThisClass::OnProfile);
	ApplyButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ApplyChanges); BackButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseSettings);
	ResetButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ResetDraft); ConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ConfirmDisplay);
	RevertButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RevertDisplay);
	for (auto* Combo : {WindowMode.Get(), Resolution.Get(), Quality.Get(), FrameLimit.Get()}) { Combo->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::OnSelection); }
	VSync->OnCheckStateChanged.AddUniqueDynamic(this, &ThisClass::OnToggle);
	for (auto* Slider : {MasterVolume.Get(), MusicVolume.Get(), EffectsVolume.Get(), DialogueVolume.Get()})
	{ Slider->OnValueChanged.AddUniqueDynamic(this, &ThisClass::OnVolume); }
	LoadDraft(); ShowConfirmation(false); SelectTab(TEXT("Screen"));
}

void UTerSettingsWidget::LoadDraft()
{
	auto* Settings = GetSettings();
	if (!Settings) { StatusText->SetText(LOCTEXT("NoSettings", "Ter 사용자 설정 클래스를 확인하세요.")); ApplyButton->SetIsEnabled(false); return; }
	TGuardValue<bool> RefreshGuard(bRefreshing, true);
	WindowMode->ClearOptions();
	for (const FText& Text : {LOCTEXT("Fullscreen", "전체 화면"), LOCTEXT("Borderless", "테두리 없는 창"), LOCTEXT("Windowed", "창 모드")}) { WindowMode->AddOption(Text.ToString()); }
	WindowMode->SetSelectedIndex(static_cast<int32>(Settings->GetFullscreenMode()));
	Resolutions.Reset(); UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
	for (FIntPoint Size : {FIntPoint(1280, 720), FIntPoint(1600, 900), FIntPoint(1920, 1080), Settings->GetScreenResolution(), Settings->GetDesktopResolution()})
	{ if (Size.X > 0 && Size.Y > 0) { Resolutions.AddUnique(Size); } }
	Resolutions.Sort([](FIntPoint A, FIntPoint B) { return A.X == B.X ? A.Y < B.Y : A.X < B.X; });
	Resolution->ClearOptions(); for (FIntPoint Size : Resolutions) { Resolution->AddOption(ResolutionLabel(Size)); }
	Resolution->SetSelectedIndex(FMath::Max(0, Resolutions.IndexOfByKey(Settings->GetScreenResolution())));
	Quality->ClearOptions();
	for (const FText& Text : {LOCTEXT("Low", "낮음"), LOCTEXT("Medium", "보통"), LOCTEXT("High", "높음"), LOCTEXT("Epic", "최상"), LOCTEXT("Cinematic", "시네마틱"), LOCTEXT("Custom", "사용자 설정")}) { Quality->AddOption(Text.ToString()); }
	int32 QualityLevel = Settings->GetOverallScalabilityLevel(); Quality->SetSelectedIndex(QualityLevel < 0 ? 5 : FMath::Min(QualityLevel, 4));
	FrameLimits = {0, 30, 60, 120, 144, 165, 240}; FrameLimits.AddUnique(Settings->GetFrameRateLimit());
	FrameLimit->ClearOptions(); for (float Rate : FrameLimits) { FrameLimit->AddOption(Rate <= 0 ? LOCTEXT("Unlimited", "제한 없음").ToString() : FString::Printf(TEXT("%.0f FPS"), Rate)); }
	FrameLimit->SetSelectedIndex(FrameLimits.IndexOfByKey(Settings->GetFrameRateLimit()));
	VSync->SetIsChecked(Settings->IsVSyncEnabled());
	MasterVolume->SetValue(Settings->MasterVolume); MusicVolume->SetValue(Settings->MusicVolume);
	EffectsVolume->SetValue(Settings->EffectsVolume); DialogueVolume->SetValue(Settings->DialogueVolume);
	UpdateVolumes(); ApplyButton->SetIsEnabled(false); StatusText->SetText(FText());
}

void UTerSettingsWidget::SelectTab(FName Tab)
{
	const TArray<FName> Names{TEXT("Screen"), TEXT("Audio"), TEXT("Controls"), TEXT("Gameplay"), TEXT("Accessibility"), TEXT("Credits"), TEXT("Profile")};
	const int32 Index = Names.IndexOfByKey(Tab); if (Index == INDEX_NONE) { return; }
	CurrentTab = Tab; SettingsPages->SetActiveWidgetIndex(FMath::Min(Index, 2));
	for (int32 I = 0; I < Tabs.Num(); ++I) { StyleTab(Tabs[I], I == Index); }
	if (Tabs.IsValidIndex(Index)) { if (auto* Label = Cast<UTextBlock>(Tabs[Index]->GetContent())) { PageTitle->SetText(Label->GetText()); } }
	PlaceholderText->SetText(LOCTEXT("Placeholder", "이 탭의 설정은 추후 추가됩니다."));
}

void UTerSettingsWidget::UpdateVolumes()
{
	const auto Update = [](USlider* Slider, UTextBlock* Label) { Label->SetText(FText::AsPercent(Slider->GetValue(), &FNumberFormattingOptions::DefaultNoGrouping())); };
	Update(MasterVolume, MasterValue); Update(MusicVolume, MusicValue); Update(EffectsVolume, EffectsValue); Update(DialogueVolume, DialogueValue);
}

void UTerSettingsWidget::MarkDirty()
{
	if (bRefreshing || bAwaitingConfirmation) { return; }
	ApplyButton->SetIsEnabled(true); StatusText->SetText(LOCTEXT("Unsaved", "적용되지 않은 변경 사항이 있습니다."));
}
void UTerSettingsWidget::OnSelection(FString, ESelectInfo::Type) { MarkDirty(); }
void UTerSettingsWidget::OnToggle(bool) { MarkDirty(); }
void UTerSettingsWidget::OnVolume(float) { UpdateVolumes(); MarkDirty(); }

void UTerSettingsWidget::ResetDraft()
{
	if (bAwaitingConfirmation) { return; }
	TGuardValue<bool> RefreshGuard(bRefreshing, true);
	WindowMode->SetSelectedIndex(1); Quality->SetSelectedIndex(2); FrameLimit->SetSelectedIndex(FrameLimits.IndexOfByKey(60.f)); VSync->SetIsChecked(false);
	if (auto* Settings = GetSettings()) { const int32 Index = Resolutions.IndexOfByKey(Settings->GetDesktopResolution()); if (Index != INDEX_NONE) { Resolution->SetSelectedIndex(Index); } }
	for (auto* Slider : {MasterVolume.Get(), MusicVolume.Get(), EffectsVolume.Get(), DialogueVolume.Get()}) { Slider->SetValue(1.f); }
	UpdateVolumes(); ApplyButton->SetIsEnabled(true); StatusText->SetText(LOCTEXT("ResetDraft", "기본값을 선택했습니다. 적용하면 저장됩니다."));
}

void UTerSettingsWidget::ApplyChanges()
{
	auto* Settings = GetSettings();
	if (!Settings || bAwaitingConfirmation || !Resolutions.IsValidIndex(Resolution->GetSelectedIndex()) || !FrameLimits.IsValidIndex(FrameLimit->GetSelectedIndex())) { return; }
	PreviousResolution = Settings->GetScreenResolution(); PreviousMode = Settings->GetFullscreenMode();
	Settings->SetScreenResolution(Resolutions[Resolution->GetSelectedIndex()]); Settings->SetFullscreenMode(static_cast<EWindowMode::Type>(WindowMode->GetSelectedIndex()));
	const bool bDisplayChanged = PreviousResolution != Settings->GetScreenResolution() || PreviousMode != Settings->GetFullscreenMode();
	const int32 QualityLevel = Quality->GetSelectedIndex(); if (QualityLevel >= 0 && QualityLevel < 5) { Settings->SetOverallScalabilityLevel(QualityLevel); }
	Settings->SetVSyncEnabled(VSync->IsChecked()); Settings->SetFrameRateLimit(FrameLimits[FrameLimit->GetSelectedIndex()]);
	Settings->MasterVolume = MasterVolume->GetValue(); Settings->MusicVolume = MusicVolume->GetValue();
	Settings->EffectsVolume = EffectsVolume->GetValue(); Settings->DialogueVolume = DialogueVolume->GetValue();
	Settings->ApplyNonResolutionSettings(); Settings->ApplyAudioSettings(GetWorld());
	const bool bPIE = GetWorld() && GetWorld()->WorldType == EWorldType::PIE;
	if (!bPIE) { Settings->ApplyResolutionSettings(false); }
	// Persist only confirmed display values until the user accepts the new mode.
	// A crash or forced close during confirmation must not retain an unusable resolution.
	if (bDisplayChanged && !bPIE)
	{
		const FIntPoint RequestedResolution = Settings->GetScreenResolution(); const auto RequestedMode = Settings->GetFullscreenMode();
		Settings->SetScreenResolution(PreviousResolution); Settings->SetFullscreenMode(PreviousMode); Settings->SaveSettings();
		Settings->SetScreenResolution(RequestedResolution); Settings->SetFullscreenMode(RequestedMode);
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
		StatusText->SetText(bPIE && bDisplayChanged ? LOCTEXT("PIEDisplay", "저장했습니다. 해상도·창 모드는 독립 실행 게임에서 적용됩니다.") : LOCTEXT("Saved", "설정을 적용하고 저장했습니다."));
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
		Settings->SetScreenResolution(PreviousResolution); Settings->SetFullscreenMode(PreviousMode);
		Settings->ApplyResolutionSettings(false); Settings->ConfirmVideoMode(); Settings->SaveSettings();
	}
	LoadDraft(); StatusText->SetText(LOCTEXT("DisplayReverted", "이전 화면 설정으로 되돌렸습니다."));
}
void UTerSettingsWidget::CloseSettings() { RevertDisplay(); DeactivateWidget(); OnClosed.Broadcast(); }
void UTerSettingsWidget::NativeDestruct() { RevertDisplay(); Super::NativeDestruct(); }
UWidget* UTerSettingsWidget::NativeGetDesiredFocusTarget() const { return TabScreen; }
bool UTerSettingsWidget::NativeOnHandleBackAction() { CloseSettings(); return true; }
FReply UTerSettingsWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::Gamepad_FaceButton_Right) { CloseSettings(); return FReply::Handled(); }
	return Super::NativeOnKeyDown(Geometry, Event);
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
