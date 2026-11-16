#include "UI/FrontEnd/TerMainMenuWidget.h"

#include "UI/FrontEnd/TerGameUserSettings.h"
#include "UI/FrontEnd/TerConfirmDialogWidget.h"
#include "UI/FrontEnd/TerControllerDiagramWidget.h"
#include "UI/Style/TerUIPalette.h"
#include "UI/Style/TerUIPanelFrame.h"
#include "UI/Style/TerUISkinWidget.h"
#include "UI/Style/TerUIStyleSettings.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/FrontEnd/TerMenuTabWidget.h"
#include "UI/FrontEnd/TerStepSlider.h"
#include "CommonInputSubsystem.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CheckBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/NamedSlot.h"
#include "Components/Overlay.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/PanelWidget.h"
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
#include "InputAction.h"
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
#include "Materials/MaterialInstanceDynamic.h"
#include "HAL/PlatformProperties.h"
#include "Player/TerPlayerController.h"
#include "Player/Input/TerInputConfig.h"
#include "Player/Input/TerInputSettings.h"
#include "TimerManager.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"
#include "World/Progress/TerGlobalWorldProgressSubsystem.h"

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

UTerSettingsChoiceButton::UTerSettingsChoiceButton(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InitIsFocusable(true);
}

TSharedRef<SWidget> UTerSettingsChoiceButton::RebuildWidget()
{
	OnClicked.AddUniqueDynamic(this, &ThisClass::HandleClicked);
	return Super::RebuildWidget();
}

void UTerSettingsChoiceButton::HandleClicked()
{
	OnPopupRequested.Broadcast(this);
}

void UTerSettingsChoiceButton::ClearOptions()
{
	Options.Reset();
	SelectedIndex = INDEX_NONE;
	RefreshValueText();
}

void UTerSettingsChoiceButton::AddOption(const FString& Option)
{
	Options.Add(Option);
}

void UTerSettingsChoiceButton::SetSelectedIndex(const int32 Index)
{
	SelectedIndex = Options.IsValidIndex(Index) ? Index : INDEX_NONE;
	RefreshValueText();
}

void UTerSettingsChoiceButton::CommitSelection(const int32 Index)
{
	if (!Options.IsValidIndex(Index) || Index == SelectedIndex) { return; }
	SetSelectedIndex(Index);
	OnSelectionChanged.Broadcast(this);
}

void UTerSettingsChoiceButton::RefreshValueText()
{
	// The value text may sit anywhere inside the button (wrapped in size boxes, overlays...): prefer the one named
	// ChoiceText, otherwise the first text block found.
	UTextBlock* Value = nullptr;
	TFunction<void(UWidget*)> Find = [&Value, &Find](UWidget* Widget)
	{
		if (!Widget || (Value && Value->GetFName() == TEXT("ChoiceText"))) { return; }
		if (UTextBlock* Text = Cast<UTextBlock>(Widget))
		{
			if (!Value || Text->GetFName() == TEXT("ChoiceText")) { Value = Text; }
		}
		else if (const UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index) { Find(Panel->GetChildAt(Index)); }
		}
	};
	Find(GetContent());
	if (Value) { Value->SetText(FText::FromString(GetSelectedOption())); }
}

UTerSettingsPopupOption::UTerSettingsPopupOption(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InitIsFocusable(true);
}

TSharedRef<SWidget> UTerSettingsPopupOption::RebuildWidget()
{
	OnClicked.AddUniqueDynamic(this, &ThisClass::HandleClicked);
	return Super::RebuildWidget();
}

void UTerSettingsPopupOption::HandleClicked()
{
	OnPicked.Broadcast(OptionIndex);
}

namespace
{
	FString ResolutionLabel(FIntPoint Point) { return FString::Printf(TEXT("%d x %d"), Point.X, Point.Y); }

	bool IsBackKey(const FKey& Key) { return Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right; }

	/**
	 * True when neither the widget nor any parent is collapsed or hidden. Rows sit in the named slot of a row skin, so
	 * the walk continues from a skin's root to the skin itself and on into the outer tree (e.g. the collapsed
	 * keyboard-only or gamepad-only row bounds).
	 */
	bool IsEffectivelyVisible(const UWidget* Widget)
	{
		for (const UWidget* Current = Widget; Current;)
		{
			const ESlateVisibility Visibility = Current->GetVisibility();
			if (Visibility == ESlateVisibility::Collapsed || Visibility == ESlateVisibility::Hidden) { return false; }
			const UWidget* Parent = Current->GetParent();
			if (!Parent)
			{
				const UUserWidget* Owner = Current->GetTypedOuter<UUserWidget>();
				Parent = Owner != Current ? Owner : nullptr;
			}
			Current = Parent;
		}
		return Widget != nullptr;
	}


	/** Forwards key presses to the settings panel while it waits for a new binding. */
	class FTerRebindCaptureProcessor : public IInputProcessor
	{
	public:
		explicit FTerRebindCaptureProcessor(UTerSettingsWidget* InOwner) : Owner(InOwner) {}
		virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& InKeyEvent) override { return Owner.IsValid() && Owner->HandleRebindKeyDown(InKeyEvent); }
		virtual bool HandleKeyUpEvent(FSlateApplication&, const FKeyEvent& InKeyEvent) override { return Owner.IsValid() && Owner->HandleRebindKeyUp(InKeyEvent); }
		virtual const TCHAR* GetDebugName() const override { return TEXT("TerSettingsRebindCapture"); }
	private:
		TWeakObjectPtr<UTerSettingsWidget> Owner;
	};

	FText CategoryDescription(const FName Tab)
	{
		if (Tab == TEXT("Language")) { return LOCTEXT("LanguageCategoryDesc", "게임에 표시되는 언어를 설정합니다."); }
		if (Tab == TEXT("Camera")) { return LOCTEXT("CameraCategoryDesc", "카메라 회전 방향, 회전 속도와 거리를 설정합니다."); }
		if (Tab == TEXT("Screen")) { return LOCTEXT("ScreenCategoryDesc", "밝기, 해상도, 화면 모드와 그래픽 품질을 설정합니다."); }
		if (Tab == TEXT("Audio")) { return LOCTEXT("AudioCategoryDesc", "음량과 사운드 출력 장치를 설정합니다."); }
		if (Tab == TEXT("Controls")) { return LOCTEXT("ControlsCategoryDesc", "감도, 진동과 키 설정을 변경합니다. 게임패드를 사용하면 컨트롤러 그림에서 버튼을 바로 바꿀 수 있습니다."); }
		return LOCTEXT("EmptyCategoryDesc", "아직 설정 항목이 없습니다.");
	}

	FText ItemDescription(const FName Item)
	{
		static const TMap<FName, FText> Descriptions{
			{TEXT("Language"), LOCTEXT("LanguageDesc", "메뉴와 자막에 표시할 언어를 선택합니다.")},
			{TEXT("InvertLookX"), LOCTEXT("InvertLookXDesc", "카메라를 좌우로 돌리는 방향을 반대로 바꿉니다.")},
			{TEXT("InvertLookY"), LOCTEXT("InvertLookYDesc", "카메라를 위아래로 돌리는 방향을 반대로 바꿉니다.")},
			{TEXT("LookSpeedX"), LOCTEXT("LookSpeedXDesc", "카메라가 좌우로 도는 속도를 조절합니다.")},
			{TEXT("LookSpeedY"), LOCTEXT("LookSpeedYDesc", "카메라가 위아래로 도는 속도를 조절합니다.")},
			{TEXT("CameraDefaultDistance"), LOCTEXT("CameraDefaultDistanceDesc", "평상시 카메라와 캐릭터 사이의 거리를 조절합니다.")},
			{TEXT("CameraCombatDistance"), LOCTEXT("CameraCombatDistanceDesc", "전투 중 카메라와 캐릭터 사이의 거리를 조절합니다.")},
			{TEXT("CameraZoomSpeed"), LOCTEXT("CameraZoomSpeedDesc", "카메라를 확대하거나 축소하는 속도를 조절합니다.")},
			{TEXT("Brightness"), LOCTEXT("BrightnessDesc", "화면 밝기를 조절합니다. 아래 아이콘이 간신히 보일 때까지 맞추세요.")},
			{TEXT("Resolution"), LOCTEXT("ResolutionDesc", "화면 해상도를 선택합니다. 변경 후 15초 안에 유지를 선택하지 않으면 이전 설정으로 돌아갑니다.")},
			{TEXT("WindowMode"), LOCTEXT("WindowModeDesc", "전체 화면, 테두리 없는 창, 창 모드 중에서 선택합니다. 변경 후 15초 안에 유지를 선택하지 않으면 이전 설정으로 돌아갑니다.")},
			{TEXT("Monitor"), LOCTEXT("MonitorDesc", "게임을 표시할 모니터를 선택합니다.")},
			{TEXT("VSync"), LOCTEXT("VSyncDesc", "프레임을 모니터 주사율에 맞춰 화면 찢어짐을 줄입니다.")},
			{TEXT("GraphicsMode"), LOCTEXT("GraphicsModeDesc", "그래픽 품질을 선택합니다. 높을수록 화질이 좋아지지만 성능 부담이 커집니다.")},
			{TEXT("MasterVolume"), LOCTEXT("MasterVolumeDesc", "전체 음량을 조절합니다. 배경음악, 효과음, 대사 음량에 함께 적용됩니다.")},
			{TEXT("MusicVolume"), LOCTEXT("MusicVolumeDesc", "배경음악 음량을 조절합니다.")},
			{TEXT("EffectsVolume"), LOCTEXT("EffectsVolumeDesc", "효과음 음량을 조절합니다.")},
			{TEXT("DialogueVolume"), LOCTEXT("DialogueVolumeDesc", "대사 음량을 조절합니다.")},
			{TEXT("AudioOutput"), LOCTEXT("AudioOutputDesc", "소리를 출력할 장치를 선택합니다. 시스템 기본값은 운영체제 설정을 따릅니다.")},
			{TEXT("MouseSensitivity"), LOCTEXT("MouseSensitivityDesc", "마우스로 카메라를 돌릴 때의 감도를 조절합니다.")},
			{TEXT("GamepadSensitivity"), LOCTEXT("GamepadSensitivityDesc", "게임패드 스틱으로 카메라를 돌릴 때의 감도를 조절합니다.")},
			{TEXT("GamepadDeadZone"), LOCTEXT("GamepadDeadZoneDesc", "스틱 입력을 무시하는 중앙 범위입니다. 손을 떼도 캐릭터나 카메라가 움직이면 값을 높이세요.")},
			{TEXT("VibrationEnabled"), LOCTEXT("VibrationEnabledDesc", "게임패드 진동을 켜거나 끕니다.")},
			{TEXT("VibrationIntensity"), LOCTEXT("VibrationIntensityDesc", "게임패드 진동 세기를 조절합니다.")}};
		const FText* Found = Descriptions.Find(Item);
		return Found ? *Found : FText();
	}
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
	TArray<UTerStepSlider*> Sliders{LookSpeedX, LookSpeedY, CameraDefaultDistance, CameraCombatDistance, CameraZoomSpeed, Brightness,
		MusicVolume, EffectsVolume, DialogueVolume, MouseSensitivity, GamepadSensitivity, GamepadDeadZone, VibrationIntensity};
	if (MasterVolume) { Sliders.Add(MasterVolume); }
	return Sliders;
}

TArray<UTerSettingsChoiceButton*> UTerSettingsWidget::GetChoices() const
{
	return {Language, GraphicsMode, WindowMode, Resolution, Monitor, AudioOutput};
}

bool UTerSettingsWidget::IsChoicePopupOpen() const
{
	return ChoicePopup && ChoicePopup->GetVisibility() != ESlateVisibility::Collapsed;
}

void UTerSettingsWidget::ConfigureSliders()
{
	const auto Configure = [](UTerStepSlider* Slider, float Min, float Max) { Slider->MinValue = Min; Slider->MaxValue = Max; Slider->NumSteps = 10; };
	for (UTerStepSlider* Slider : {MusicVolume.Get(), EffectsVolume.Get(), DialogueVolume.Get(), VibrationIntensity.Get()}) { Configure(Slider, 0.f, 1.f); }
	for (UTerStepSlider* Slider : {LookSpeedX.Get(), LookSpeedY.Get(), MouseSensitivity.Get(), GamepadSensitivity.Get()}) { Configure(Slider, 0.25f, 1.75f); }
	for (UTerStepSlider* Slider : {CameraDefaultDistance.Get(), CameraCombatDistance.Get(), CameraZoomSpeed.Get()}) { Configure(Slider, 0.5f, 1.5f); }
	Configure(Brightness, 1.7f, 2.7f);
	Configure(GamepadDeadZone, 0.f, 0.5f);
	if (MasterVolume) { Configure(MasterVolume, 0.f, 1.f); }
}

void UTerSettingsOptionRow::NativePreConstruct()
{
	if (Slot_Controller && Slot_Controller->GetContent() && !GetRowContent())
	{
		SetRowContent(Slot_Controller->GetContent());
	}
	Super::NativePreConstruct();
}

void UTerSettingsOptionRow::SetValueText(const FText& Text)
{
	if (ValueText)
	{
		ValueText->SetText(Text);
	}
}

void UTerSettingsOptionRow::ApplyVisuals()
{
	Super::ApplyVisuals();
	if (BaseMaterial && FocusColorMaterial.Get() != BaseMaterial.Get())
	{
		BaseMaterial->SetVectorParameterValue(TEXT("FocusColor"), FocusColor);
		FocusColorMaterial = BaseMaterial.Get();
	}
}

void UTerSettingsOptionRow::ActivateAppearance()
{
	if (UTerSettingsWidget* Options = GetTypedOuter<UTerSettingsWidget>())
	{
		Options->SelectOptionRow(this);
	}
}

FReply UTerSettingsOptionRow::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton && Control && Control->GetIsEnabled())
	{
		ActivateAppearance();
	}
	return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}

FReply UTerSettingsOptionRow::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	const bool bConfirm = Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom;
	const bool bAdjustSlider = Cast<UTerStepSlider>(Control) &&
		(Key == EKeys::Left || Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_DPad_Right);
	if ((bConfirm || bAdjustSlider) && Control && Control->GetIsEnabled())
	{
		ActivateAppearance();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void UTerSettingsWidget::SelectOptionRow(UTerSettingsOptionRow* Row)
{
	// --- 값을 바꾼 행을 기록만 한다. 선택·반전(텍스트가 어두워지는) 연출은 쓰지 않는다.
	SelectedOptionRow = Row;
}

UWidget* UTerSettingsWidget::FindOptionWidget(const FName Name) const
{
	for (const UWidget* Container : {static_cast<UWidget*>(CategoryTabs.Get()), LanguagePage.Get(), CameraPage.Get(), ScreenPage.Get(),
		AudioPage.Get(), ControlsPage.Get(), PlaceholderPage.Get()})
	{
		if (const UUserWidget* Section = Cast<UUserWidget>(Container))
		{
			if (UWidget* Widget = Section->GetWidgetFromName(Name))
			{
				return Widget;
			}
		}
	}
	return GetWidgetFromName(Name);
}

bool UTerSettingsWidget::BindOptionWidgets()
{
	const auto Bind = [this](auto& Target, const FName Name)
	{
		if (Target)
		{
			return;
		}
		using FWidgetType = std::remove_pointer_t<decltype(Target.Get())>;
		UWidget* Widget = FindOptionWidget(Name);
		if (const UTerSettingsOptionRow* Row = Cast<UTerSettingsOptionRow>(Widget))
		{
			Widget = Row->GetControl();
		}
		Target = Cast<FWidgetType>(Widget);
	};
	Bind(TabLanguage, GET_MEMBER_NAME_CHECKED(ThisClass, TabLanguage));
	Bind(TabGameplay, GET_MEMBER_NAME_CHECKED(ThisClass, TabGameplay));
	Bind(TabCamera, GET_MEMBER_NAME_CHECKED(ThisClass, TabCamera));
	Bind(TabScreen, GET_MEMBER_NAME_CHECKED(ThisClass, TabScreen));
	Bind(TabAudio, GET_MEMBER_NAME_CHECKED(ThisClass, TabAudio));
	Bind(TabMisc, GET_MEMBER_NAME_CHECKED(ThisClass, TabMisc));
	Bind(TabControls, GET_MEMBER_NAME_CHECKED(ThisClass, TabControls));
	Bind(Language, GET_MEMBER_NAME_CHECKED(ThisClass, Language));
	Bind(InvertLookX, GET_MEMBER_NAME_CHECKED(ThisClass, InvertLookX));
	Bind(InvertLookY, GET_MEMBER_NAME_CHECKED(ThisClass, InvertLookY));
	Bind(LookSpeedX, GET_MEMBER_NAME_CHECKED(ThisClass, LookSpeedX));
	Bind(LookSpeedY, GET_MEMBER_NAME_CHECKED(ThisClass, LookSpeedY));
	Bind(CameraDefaultDistance, GET_MEMBER_NAME_CHECKED(ThisClass, CameraDefaultDistance));
	Bind(CameraCombatDistance, GET_MEMBER_NAME_CHECKED(ThisClass, CameraCombatDistance));
	Bind(CameraZoomSpeed, GET_MEMBER_NAME_CHECKED(ThisClass, CameraZoomSpeed));
	Bind(Brightness, GET_MEMBER_NAME_CHECKED(ThisClass, Brightness));
	Bind(GraphicsMode, GET_MEMBER_NAME_CHECKED(ThisClass, GraphicsMode));
	Bind(WindowMode, GET_MEMBER_NAME_CHECKED(ThisClass, WindowMode));
	Bind(Resolution, GET_MEMBER_NAME_CHECKED(ThisClass, Resolution));
	Bind(Monitor, GET_MEMBER_NAME_CHECKED(ThisClass, Monitor));
	Bind(VSync, GET_MEMBER_NAME_CHECKED(ThisClass, VSync));
	Bind(MasterVolume, GET_MEMBER_NAME_CHECKED(ThisClass, MasterVolume));
	Bind(MusicVolume, GET_MEMBER_NAME_CHECKED(ThisClass, MusicVolume));
	Bind(EffectsVolume, GET_MEMBER_NAME_CHECKED(ThisClass, EffectsVolume));
	Bind(DialogueVolume, GET_MEMBER_NAME_CHECKED(ThisClass, DialogueVolume));
	Bind(AudioOutput, GET_MEMBER_NAME_CHECKED(ThisClass, AudioOutput));
	Bind(MouseSensitivity, GET_MEMBER_NAME_CHECKED(ThisClass, MouseSensitivity));
	Bind(GamepadSensitivity, GET_MEMBER_NAME_CHECKED(ThisClass, GamepadSensitivity));
	Bind(GamepadDeadZone, GET_MEMBER_NAME_CHECKED(ThisClass, GamepadDeadZone));
	Bind(VibrationEnabled, GET_MEMBER_NAME_CHECKED(ThisClass, VibrationEnabled));
	Bind(VibrationIntensity, GET_MEMBER_NAME_CHECKED(ThisClass, VibrationIntensity));
	Bind(KeyBindingsList, GET_MEMBER_NAME_CHECKED(ThisClass, KeyBindingsList));
	Bind(KeyBindingsHeader, GET_MEMBER_NAME_CHECKED(ThisClass, KeyBindingsHeader));
	Bind(ControlsDeviceTitle, GET_MEMBER_NAME_CHECKED(ThisClass, ControlsDeviceTitle));
	Bind(ControllerDiagram, GET_MEMBER_NAME_CHECKED(ThisClass, ControllerDiagram));
	Bind(PlaceholderText, GET_MEMBER_NAME_CHECKED(ThisClass, PlaceholderText));
	Bind(WindowModeBounds, GET_MEMBER_NAME_CHECKED(ThisClass, WindowModeBounds));
	Bind(ResolutionBounds, GET_MEMBER_NAME_CHECKED(ThisClass, ResolutionBounds));
	Bind(MonitorBounds, GET_MEMBER_NAME_CHECKED(ThisClass, MonitorBounds));
	Bind(VSyncBounds, GET_MEMBER_NAME_CHECKED(ThisClass, VSyncBounds));
	// --- 행 위젯으로 바뀐 화면 페이지에는 별도 Bounds가 없으므로 각 컨트롤의 행을 표시 단위로 쓴다.
	if (!WindowModeBounds) { WindowModeBounds = Cast<UTerSettingsOptionRow>(FindOptionWidget(GET_MEMBER_NAME_CHECKED(ThisClass, WindowMode))); }
	if (!ResolutionBounds) { ResolutionBounds = Cast<UTerSettingsOptionRow>(FindOptionWidget(GET_MEMBER_NAME_CHECKED(ThisClass, Resolution))); }
	if (!MonitorBounds) { MonitorBounds = Cast<UTerSettingsOptionRow>(FindOptionWidget(GET_MEMBER_NAME_CHECKED(ThisClass, Monitor))); }
	if (!VSyncBounds) { VSyncBounds = Cast<UTerSettingsOptionRow>(FindOptionWidget(GET_MEMBER_NAME_CHECKED(ThisClass, VSync))); }

	return TabLanguage && TabGameplay && TabCamera && TabScreen && TabAudio
		&& TabMisc && TabControls && Language && InvertLookX && InvertLookY
		&& LookSpeedX && LookSpeedY && CameraDefaultDistance && CameraCombatDistance && CameraZoomSpeed
		&& Brightness && GraphicsMode && WindowMode && Resolution && Monitor
		&& VSync && WindowModeBounds && ResolutionBounds && MonitorBounds && VSyncBounds
		&& MusicVolume && EffectsVolume && DialogueVolume && AudioOutput && MouseSensitivity
		&& GamepadSensitivity && GamepadDeadZone && VibrationEnabled && VibrationIntensity && KeyBindingsList
		&& KeyBindingsHeader && ControlsDeviceTitle && ControllerDiagram && PlaceholderText;
}

UTerSettingsOptionRow* UTerSettingsWidget::FindOptionRow(const UWidget* Control) const
{
	return Control ? Control->GetTypedOuter<UTerSettingsOptionRow>() : nullptr;
}

FName UTerSettingsWidget::GetOptionName(const UWidget* Control) const
{
	if (const UTerSettingsOptionRow* Row = FindOptionRow(Control))
	{
		return Row->GetFName();
	}
	return Control ? Control->GetFName() : NAME_None;
}

FText UTerSettingsWidget::GetOptionLabel(const UWidget* Control) const
{
	if (const UTerSettingsOptionRow* Row = FindOptionRow(Control))
	{
		return Row->LabelText;
	}
	if (Control)
	{
		const FName LabelName = FName(*(Control->GetName() + TEXT("Label")));
		if (const UTextBlock* Label = Cast<UTextBlock>(GetWidgetFromName(LabelName)))
		{
			return Label->GetText();
		}
	}
	return FText();
}

void UTerSettingsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	bOptionWidgetsBound = BindOptionWidgets();
	if (!ensureMsgf(bOptionWidgetsBound, TEXT("Options widget has missing controls."))) { return; }
	CategoryTabWidgets = {TabLanguage, TabGameplay, TabCamera, TabScreen, TabAudio, TabMisc, TabControls};
	Tabs.Reset(CategoryTabWidgets.Num());
	for (UTerMenuTabWidget* CategoryTab : CategoryTabWidgets)
	{
		// --- 카테고리 탭은 포커스가 곧 페이지 선택이므로 호버만으로 포커스를 옮기지 않는다.
		CategoryTab->SetFocusOnHover(false);
		Tabs.Add(CategoryTab->GetButton());
	}
	TabLanguage->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OnLanguageTab); TabGameplay->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OnGameplayTab);
	TabCamera->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OnCameraTab); TabScreen->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OnScreenTab);
	TabAudio->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OnAudioTab); TabMisc->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OnMiscTab);
	TabControls->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OnControlsTab);
	ConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ConfirmDisplay);
	RevertButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RevertDisplay);
	UTerUISkinStyle* ActionStyle = UTerUIStyleSettings::Get().ActionStyle.Get();
	for (UButton* ActionButton : {ConfirmButton.Get(), RevertButton.Get()})
	{
		// Footer and display-confirmation actions use the shared action skin (placed in the WBP; wrapped here if missing).
		UTerUIButtonSkin::Wrap(ActionButton, ActionStyle);
	}
	for (UTerSettingsChoiceButton* Choice : GetChoices())
	{
		Choice->OnSelectionChanged.RemoveAll(this); Choice->OnSelectionChanged.AddUObject(this, &ThisClass::HandleChoiceChanged);
		Choice->OnPopupRequested.RemoveAll(this); Choice->OnPopupRequested.AddUObject(this, &ThisClass::OpenChoicePopup);
		// --- 콤보 박스 외형은 WBP_OptionsChoiceRow의 버튼 스타일을 그대로 쓴다.
	}
	for (auto* Toggle : {VSync.Get(), InvertLookX.Get(), InvertLookY.Get(), VibrationEnabled.Get()})
	{
		Toggle->OnCheckStateChanged.AddUniqueDynamic(this, &ThisClass::OnToggle);
	}
	ConfigureSliders();
	for (UTerStepSlider* Slider : GetSliders())
	{
		if (Slider != Brightness) { Slider->OnValueChanged.AddUniqueDynamic(this, &ThisClass::OnSliderValue); }
	}
	Brightness->OnValueChanged.AddUniqueDynamic(this, &ThisClass::OnBrightnessValue);
	Brightness->OnInteractionChanged.RemoveAll(this);
	Brightness->OnInteractionChanged.AddUObject(this, &ThisClass::HandleSliderInteraction);
	ControllerDiagram->OnBindingSelected.RemoveAll(this); ControllerDiagram->OnBindingSelected.AddUObject(this, &ThisClass::HandleDiagramSelected);
	ControllerDiagram->OnBindingActivated.RemoveAll(this); ControllerDiagram->OnBindingActivated.AddUObject(this, &ThisClass::HandleDiagramActivated);
	ResetAllHint->SetHint(ETerUIKeyHint::ResetAll); ResetAllHint->SetLabel(LOCTEXT("ResetAllHint", "전체 초기화"));
	ResetHint->SetHint(ETerUIKeyHint::Reset); ResetHint->SetLabel(LOCTEXT("ResetCategoryHint", "카테고리 초기화"));
	ConfirmHint->SetHint(ETerUIKeyHint::Confirm); ConfirmHint->SetLabel(LOCTEXT("ConfirmHint", "결정"));
	BackHint->SetHint(ETerUIKeyHint::Back); BackHint->SetLabel(LOCTEXT("BackHint", "뒤로"));
	ResetAllHint->OnClicked.AddUniqueDynamic(this, &ThisClass::OnResetAllClicked);
	ResetHint->OnClicked.AddUniqueDynamic(this, &ThisClass::OnResetCategoryClicked);
	ConfirmHint->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleKeyHintConfirm);
	BackHint->OnClicked.AddUniqueDynamic(this, &ThisClass::OnBackClicked);
	if (RebindCancelHint)
	{
		RebindCancelHint->OnClicked.AddUniqueDynamic(this, &ThisClass::CancelRebind);
	}
	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (UCommonInputSubsystem* CommonInput = UCommonInputSubsystem::Get(LocalPlayer))
		{
			CurrentInputType = CommonInput->GetCurrentInputType();
			CommonInput->OnInputMethodChangedNative.RemoveAll(this);
			CommonInput->OnInputMethodChangedNative.AddUObject(this, &ThisClass::HandleInputMethodChanged);
		}
	}
	ShowRebindModal(false);
	ShowBrightnessPanel(false);
	ChoicePopup->SetVisibility(ESlateVisibility::Collapsed);
	LoadValues(); ShowConfirmation(false);
	FocusColumn = EFocusColumn::Categories;
	SelectTab(GetTabNames()[0]);
	UpdateDevicePresentation();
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
	const FString Current = UTerPIESettingsSubsystem::GetGameCulture(this);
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

void UTerSettingsWidget::LoadValues()
{
	auto* Settings = GetSettings();
	if (!Settings) { StatusText->SetText(LOCTEXT("NoSettings", "Ter 사용자 설정 클래스를 확인하세요.")); return; }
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
	if (MasterVolume) { MasterVolume->SetValue(Settings->MasterVolume); }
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
	UTerGameUserSettings::ApplyDisplayGamma(Settings->Brightness);
	// Key rows are built only when the Controls page is selected; constructing this hidden list here duplicates that work.
	UpdateSliderLabels();
	StatusText->SetText(FText());
}

void UTerSettingsWidget::SelectTab(FName Tab)
{
	const int32 Index = GetTabNames().IndexOfByKey(Tab); if (Index == INDEX_NONE) { return; }
	if (Tab != CurrentTab) { SelectOptionRow(nullptr); }
	if (Tab != CurrentTab && !bAwaitingConfirmation) { StatusText->SetText(FText()); }
	CurrentTab = Tab;
	UWidget* Page = Tab == TEXT("Language") ? LanguagePage.Get() : Tab == TEXT("Camera") ? CameraPage.Get() : Tab == TEXT("Screen") ? ScreenPage.Get()
		: Tab == TEXT("Audio") ? AudioPage.Get() : Tab == TEXT("Controls") ? ControlsPage.Get() : PlaceholderPage.Get();
	SettingsPages->SetActiveWidget(Page);
	if (CategoryTabWidgets.IsValidIndex(Index))
	{
		PageTitle->SetText(CategoryTabWidgets[Index]->Label);
	}
	PlaceholderText->SetText(LOCTEXT("Placeholder", "아직 없음"));
	if (Tab != TEXT("Screen")) { ShowBrightnessPanel(false); }
	SettingsScroll->ScrollToStart();
	LastFocusedItem.Reset();
	if (Tab == TEXT("Controls")) { SyncKeyBindingRows(); }
	RefreshNavigation();
	StyleCategories();
	if (FocusColumn == EFocusColumn::Categories) { ShowCategoryDescription(); }
}

UButton* UTerSettingsWidget::GetTabButton(const FName Tab) const
{
	const int32 Index = GetTabNames().IndexOfByKey(Tab);
	return Tabs.IsValidIndex(Index) ? Tabs[Index].Get() : nullptr;
}

void UTerSettingsWidget::StyleCategories()
{
	for (int32 Index = 0; Index < CategoryTabWidgets.Num(); ++Index)
	{
		CategoryTabWidgets[Index]->SetSelected(GetTabNames()[Index] == CurrentTab);
	}
}

void UTerSettingsWidget::StyleItem(UWidget* Item, const bool bFocused) const
{
	// Skins highlight on their own; popup choices also mark the current value.
	if (const UTerSettingsPopupOption* Option = Cast<UTerSettingsPopupOption>(Item))
	{
		if (UTerUIButtonSkin* Skin = UTerUIButtonSkin::FindIn(Option)) { Skin->SetSelected(PopupOwner && PopupOwner->GetSelectedIndex() == Option->OptionIndex); }
	}
}

void UTerSettingsWidget::UpdateSliderLabels()
{
	// Optional "<Slider>Value" (or legacy audio "<Name>Value") labels show the 0..10 step.
	static const TMap<FName, FName> LegacyLabels{{TEXT("MusicVolume"), TEXT("MusicValue")}, {TEXT("EffectsVolume"), TEXT("EffectsValue")},
		{TEXT("DialogueVolume"), TEXT("DialogueValue")}};
	for (UTerStepSlider* Slider : GetSliders())
	{
		if (UTerSettingsOptionRow* Row = FindOptionRow(Slider))
		{
			Row->SetValueText(FText::AsNumber(Slider->GetStep()));
			continue;
		}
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

void UTerSettingsWidget::SyncKeyBindingRows()
{
	if (!KeyBindingsList || !WidgetTree) { return; }
	KeyBindingRows.Reset();
	ScrollFocusWidgets = {MouseSensitivity, GamepadSensitivity, GamepadDeadZone, VibrationEnabled, VibrationIntensity};
	UEnhancedInputUserSettings* UserSettings = GetInputUserSettings();
	if (UserSettings)
	{
		// The UI Client bundle preloads the same InputConfig as the player controller before this widget is shown.
		if (const UTerInputConfig* InputData = GetDefault<UTerInputSettings>()->PlayerInputConfig.Get())
		{
			for (const FTerInputMappingContextAndPriority& Mapping : InputData->DefaultMappings)
			{
				if (Mapping.InputMapping) { UserSettings->RegisterInputMappingContext(Mapping.InputMapping); }
			}
		}
	}
	const UEnhancedPlayerMappableKeyProfile* Profile = UserSettings ? UserSettings->GetActiveKeyProfile() : nullptr;
	const bool bGamepad = CurrentInputType == ECommonInputType::Gamepad;
	if (bGamepad) { ScrollFocusWidgets.Add(ControllerDiagram); }
	if (!Profile)
	{
		for (TPair<FName, FTerKeyBindingRowWidgets>& Pair : KeyBindingRowWidgets)
		{
			if (UWidget* Root = Pair.Value.Root.Get()) { Root->SetVisibility(ESlateVisibility::Collapsed); }
		}
		UTextBlock* Empty = KeyBindingsEmptyMessage.Get();
		if (!Empty)
		{
			Empty = WidgetTree->ConstructWidget<UTextBlock>();
			Empty->SetText(LOCTEXT("NoMappings", "플레이어 입력 매핑을 불러오는 중입니다."));
			KeyBindingsList->AddChildToVerticalBox(Empty)->SetPadding(FMargin(0.f, 16.f));
			KeyBindingsEmptyMessage = Empty;
		}
		Empty->SetVisibility(ESlateVisibility::HitTestInvisible);
		ControllerDiagram->SetBindings({});
		return;
	}
	if (UTextBlock* Empty = KeyBindingsEmptyMessage.Get()) { Empty->SetVisibility(ESlateVisibility::Collapsed); }

	KeyBindingsHeader->SetText(LOCTEXT("KeyboardBindingsHeader", "키 설정     주 입력 / 보조 입력"));

	const auto ResolveKey = [](const FPlayerKeyMapping& Mapping)
	{
		return Mapping.GetCurrentKey().IsValid() ? Mapping.GetCurrentKey() : Mapping.GetDefaultKey();
	};

	TMap<FKey, int32> KeyUsage;
	for (const TPair<FName, FKeyMappingRow>& Row : Profile->GetPlayerMappingRows())
	{
		for (const FPlayerKeyMapping& Mapping : Row.Value.Mappings)
		{
			const FKey Key = ResolveKey(Mapping);
			if (Key.IsValid() && Key.IsGamepadKey() == bGamepad) { KeyUsage.FindOrAdd(Key)++; }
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
		// Saved profiles can keep rows from mappings no current IMC defines; they cannot be used, so they are hidden.
		if (!UserSettings->FindInputActionForMapping(Pair.Key)) { continue; }
		FBindingRowView View;
		View.MappingName = Pair.Key;
		for (const FPlayerKeyMapping& Mapping : Pair.Value.Mappings)
		{
			View.UsedSlots.Add(static_cast<int32>(Mapping.GetSlot()));
			const FKey Key = ResolveKey(Mapping);
			if (Key.IsValid() && Key.IsGamepadKey() == bGamepad)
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

	if (bGamepad)
	{
		// The controller picture is the gamepad key list: one label per bound action, drawn at its button.
		TArray<FTerControllerBindingEntry> Entries;
		Entries.Add({EKeys::Gamepad_LeftThumbstick, LOCTEXT("MoveLocked", "이동"), NAME_None, 0, true});
		Entries.Add({EKeys::Gamepad_RightThumbstick, LOCTEXT("CameraLocked", "카메라"), NAME_None, 0, true});
		for (const FBindingRowView& View : Rows)
		{
			for (const FPlayerKeyMapping* Mapping : View.Mappings)
			{
				FTerControllerBindingEntry Entry;
				Entry.Key = ResolveKey(*Mapping);
				Entry.MappingName = View.MappingName;
				Entry.MappingSlot = static_cast<int32>(Mapping->GetSlot());
				Entry.Label = View.DisplayName.IsEmpty() ? FText::FromName(View.MappingName) : View.DisplayName;
				Entries.Add(MoveTemp(Entry));
			}
		}
		ControllerDiagram->SetBindings(Entries);
		return;
	}

	FSlateFontInfo RowFont = PageTitle->GetFont(); RowFont.Size = 18;
	const UTerUIStyleSettings& StyleSettings = UTerUIStyleSettings::Get();
	UTerUISkinStyle* OptionRowStyle = StyleSettings.OptionRowStyle.Get();
	UTerUISkinStyle* ActionStyle = StyleSettings.ActionStyle.Get();
	const auto AddRow = [&](FName MappingName, const FText& DisplayName, const TArray<const FPlayerKeyMapping*>& Mappings, const TSet<int32>& UsedSlots)
	{
		bool bWarning = Mappings.IsEmpty() || !ResolveKey(*Mappings[0]).IsValid();
		for (const FPlayerKeyMapping* Mapping : Mappings)
		{
			if (const int32* Count = KeyUsage.Find(ResolveKey(*Mapping)); Count && *Count > 1) { bWarning = true; }
		}
		// Same row skin as the designer rows; duplicates and unassigned keys use its warning look.
		UTerUIRowSkin* Highlight = UTerUIRowSkin::Create(this, OptionRowStyle);
		USizeBox* Bounds = WidgetTree->ConstructWidget<USizeBox>(); Bounds->SetHeightOverride(64.f);
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(); Bounds->AddChild(Row);
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
		const FText ResolvedDisplayName = DisplayName.IsEmpty() ? FText::FromName(MappingName) : DisplayName;
		Label->SetText(FText::Format(LOCTEXT("BindingRowLabel", "{0}{1}"),
			bWarning ? FText::FromString(TEXT("!  ")) : FText(), ResolvedDisplayName));
		Label->SetFont(RowFont);
		UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(Label);
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); LabelSlot->SetVerticalAlignment(VAlign_Center);
		LabelSlot->SetPadding(FMargin(0.f, 0.f, 24.f, 0.f));

		TArray<const FPlayerKeyMapping*> VisibleMappings = Mappings;
		FTerKeyBindingRowWidgets CachedRow;
		CachedRow.DisplayName = ResolvedDisplayName;
		CachedRow.Skin = Highlight;
		CachedRow.Label = Label;
		while (VisibleMappings.Num() < 2) { VisibleMappings.Add(nullptr); }
		for (int32 Column = 0; Column < 2; ++Column)
		{
			const FPlayerKeyMapping* Mapping = VisibleMappings[Column];
			int32 Slot = Mapping ? static_cast<int32>(Mapping->GetSlot()) : 0;
			if (!Mapping)
			{
				while (UsedSlots.Contains(Slot) && Slot < static_cast<int32>(EPlayerMappableKeySlot::Max)) { ++Slot; }
			}
			UTerSettingsKeyBindButton* Button = WidgetTree->ConstructWidget<UTerSettingsKeyBindButton>();
			Button->MappingName = MappingName; Button->MappingSlot = Slot; Button->ActionLabel = ResolvedDisplayName;
			Button->CurrentKey = Mapping ? ResolveKey(*Mapping) : FKey();
			Button->OnRebindRequested.AddUniqueDynamic(this, &ThisClass::OnRebindRequested);
			UTerUIButtonSkin::Wrap(Button, ActionStyle,
				Mapping && Button->CurrentKey.IsValid() ? Button->CurrentKey.GetDisplayName() : LOCTEXT("UnassignedKey", "미할당"));
			USizeBox* ButtonBounds = WidgetTree->ConstructWidget<USizeBox>(); ButtonBounds->SetWidthOverride(176.f); ButtonBounds->SetHeightOverride(48.f);
			ButtonBounds->AddChild(Button);
			UHorizontalBoxSlot* ButtonSlot = Row->AddChildToHorizontalBox(ButtonBounds); ButtonSlot->SetVerticalAlignment(VAlign_Center);
			if (Column == 0) { ButtonSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f)); }
			CachedRow.Buttons.Add(Button);
		}
		UWidget* Root = Highlight ? static_cast<UWidget*>(Highlight) : static_cast<UWidget*>(Bounds);
		CachedRow.Root = Root;
		if (Highlight)
		{
			Highlight->SetRowContent(Bounds);
			Highlight->SetWarning(bWarning);
			KeyBindingsList->AddChildToVerticalBox(Root)->SetPadding(FMargin(0.f, 4.f));
		}
		else { KeyBindingsList->AddChildToVerticalBox(Root)->SetPadding(FMargin(0.f, 4.f)); }
		KeyBindingRowWidgets.Add(MappingName, MoveTemp(CachedRow));
	};

	TSet<FName> DesiredMappings;
	for (const FBindingRowView& View : Rows) { DesiredMappings.Add(View.MappingName); }
	TArray<FName> CachedMappings;
	KeyBindingRowWidgets.GetKeys(CachedMappings);
	for (const FName MappingName : CachedMappings)
	{
		if (DesiredMappings.Contains(MappingName)) { continue; }
		if (const FTerKeyBindingRowWidgets* Cached = KeyBindingRowWidgets.Find(MappingName))
		{
			if (UWidget* Root = Cached->Root.Get()) { KeyBindingsList->RemoveChild(Root); }
		}
		KeyBindingRowWidgets.Remove(MappingName);
	}

	for (const FBindingRowView& View : Rows)
	{
		FTerKeyBindingRowWidgets* Cached = KeyBindingRowWidgets.Find(View.MappingName);
		const bool bValidCachedRow = Cached && Cached->Root.IsValid() && Cached->Label.IsValid()
			&& Cached->Buttons.Num() == 2 && Cached->Buttons[0].IsValid() && Cached->Buttons[1].IsValid();
		if (!bValidCachedRow)
		{
			if (Cached)
			{
				if (UWidget* Root = Cached->Root.Get()) { KeyBindingsList->RemoveChild(Root); }
				KeyBindingRowWidgets.Remove(View.MappingName);
			}
			AddRow(View.MappingName, View.DisplayName, View.Mappings, View.UsedSlots);
			Cached = KeyBindingRowWidgets.Find(View.MappingName);
		}
		if (Cached)
		{
			Cached->DisplayName = View.DisplayName.IsEmpty() ? FText::FromName(View.MappingName) : View.DisplayName;
			if (UWidget* Root = Cached->Root.Get()) { Root->SetVisibility(ESlateVisibility::Visible); }
		}
	}

	RefreshKeyBindingRows(NAME_None);
	for (int32 RowIndex = 0; RowIndex < Rows.Num(); ++RowIndex)
	{
		const FTerKeyBindingRowWidgets* Cached = KeyBindingRowWidgets.Find(Rows[RowIndex].MappingName);
		if (!Cached) { continue; }
		if (UWidget* Root = Cached->Root.Get()) { KeyBindingsList->ShiftChild(RowIndex, Root); }
		TArray<TWeakObjectPtr<UWidget>> RowButtons;
		for (const TWeakObjectPtr<UTerSettingsKeyBindButton>& Button : Cached->Buttons)
		{
			if (Button.IsValid())
			{
				ScrollFocusWidgets.Add(Button.Get());
				RowButtons.Add(Button.Get());
			}
		}
		if (!RowButtons.IsEmpty()) { KeyBindingRows.Add(MoveTemp(RowButtons)); }
	}
}

bool UTerSettingsWidget::RefreshKeyBindingRows(const FName MappingName, const FName AdditionalMappingName)
{
	if (CurrentInputType == ECommonInputType::Gamepad) { return false; }
	const UEnhancedInputUserSettings* UserSettings = GetInputUserSettings();
	const UEnhancedPlayerMappableKeyProfile* Profile = UserSettings ? UserSettings->GetActiveKeyProfile() : nullptr;
	if (!Profile) { return false; }
	const TMap<FName, FKeyMappingRow>& MappingRows = Profile->GetPlayerMappingRows();
	const auto ResolveKey = [](const FPlayerKeyMapping& Mapping)
	{
		return Mapping.GetCurrentKey().IsValid() ? Mapping.GetCurrentKey() : Mapping.GetDefaultKey();
	};
	TMap<FKey, int32> KeyUsage;
	for (const TPair<FName, FKeyMappingRow>& Row : MappingRows)
	{
		for (const FPlayerKeyMapping& Mapping : Row.Value.Mappings)
		{
			const FKey Key = ResolveKey(Mapping);
			if (Key.IsValid() && !Key.IsGamepadKey()) { KeyUsage.FindOrAdd(Key)++; }
		}
	}
	const auto RefreshRow = [&](const FName Name)
	{
		FTerKeyBindingRowWidgets* Widgets = KeyBindingRowWidgets.Find(Name);
		const FKeyMappingRow* MappingRow = MappingRows.Find(Name);
		if (!Widgets || !MappingRow) { return false; }
		TArray<const FPlayerKeyMapping*> Mappings;
		for (const FPlayerKeyMapping& Mapping : MappingRow->Mappings)
		{
			const FKey Key = ResolveKey(Mapping);
			if (Key.IsValid() && !Key.IsGamepadKey()) { Mappings.Add(&Mapping); }
		}
		Mappings.Sort([](const FPlayerKeyMapping& A, const FPlayerKeyMapping& B)
		{
			return static_cast<int32>(A.GetSlot()) < static_cast<int32>(B.GetSlot());
		});
		TSet<int32> UsedSlots;
		for (const FPlayerKeyMapping& Mapping : MappingRow->Mappings)
		{
			UsedSlots.Add(static_cast<int32>(Mapping.GetSlot()));
		}
		bool bWarning = Mappings.IsEmpty() || !ResolveKey(*Mappings[0]).IsValid();
		for (const FPlayerKeyMapping* Mapping : Mappings)
		{
			if (const int32* Count = KeyUsage.Find(ResolveKey(*Mapping)); Count && *Count > 1) { bWarning = true; }
		}
		if (UTextBlock* Label = Widgets->Label.Get())
		{
			Label->SetText(FText::Format(LOCTEXT("BindingRowLabel", "{0}{1}"),
				bWarning ? FText::FromString(TEXT("!  ")) : FText(), Widgets->DisplayName));
		}
		if (UTerUIRowSkin* Skin = Widgets->Skin.Get()) { Skin->SetWarning(bWarning); }
		for (int32 ButtonIndex = 0; ButtonIndex < Widgets->Buttons.Num(); ++ButtonIndex)
		{
			UTerSettingsKeyBindButton* Button = Widgets->Buttons[ButtonIndex].Get();
			if (!Button) { return false; }
			const FPlayerKeyMapping* Matching = Mappings.IsValidIndex(ButtonIndex) ? Mappings[ButtonIndex] : nullptr;
			int32 Slot = Matching ? static_cast<int32>(Matching->GetSlot()) : 0;
			if (!Matching)
			{
				while (UsedSlots.Contains(Slot) && Slot < static_cast<int32>(EPlayerMappableKeySlot::Max)) { ++Slot; }
			}
			Button->MappingName = Name;
			Button->MappingSlot = Slot;
			Button->ActionLabel = Widgets->DisplayName;
			Button->CurrentKey = Matching ? ResolveKey(*Matching) : FKey();
			if (UTerUIButtonSkin* ButtonSkin = UTerUIButtonSkin::FindIn(Button))
			{
				ButtonSkin->SetLabelText(Button->CurrentKey.IsValid()
					? Button->CurrentKey.GetDisplayName() : LOCTEXT("UnassignedKey", "미할당"));
			}
		}
		return true;
	};
	if (MappingName.IsNone())
	{
		for (const TPair<FName, FTerKeyBindingRowWidgets>& Pair : KeyBindingRowWidgets)
		{
			if (!RefreshRow(Pair.Key)) { return false; }
		}
		return true;
	}
	if (!RefreshRow(MappingName)) { return false; }
	return AdditionalMappingName.IsNone() || AdditionalMappingName == MappingName || RefreshRow(AdditionalMappingName);
}

void UTerSettingsWidget::HandleInputMethodChanged(ECommonInputType NewInputType)
{
	if (CurrentInputType == NewInputType) { return; }
	if (bAwaitingRebind)
	{
		EndRebindCapture();
		ShowRebindModal(false);
	}
	CurrentInputType = NewInputType;
	if (CurrentTab == TEXT("Controls")) { SyncKeyBindingRows(); }
	UpdateDevicePresentation();
	if (CurrentTab == TEXT("Controls") && FocusColumn == EFocusColumn::Items) { FocusItems(); }
}

void UTerSettingsWidget::UpdateDevicePresentation()
{
	const bool bGamepad = CurrentInputType == ECommonInputType::Gamepad;
	FString GamepadName;
	TerUIKeyIcons::GetInputType(GetOwningLocalPlayer(), &GamepadName);
	const bool bPlayStation = bGamepad && TerUIKeyIcons::IsPlayStationGamepad(GamepadName);
	const bool bNintendo = bGamepad && TerUIKeyIcons::IsNintendoGamepad(GamepadName);
	ControllerDiagram->SetControllerLayout(bPlayStation ? ETerControllerLayout::PlayStation
		: bNintendo ? ETerControllerLayout::Nintendo : ETerControllerLayout::Xbox);
	ControlsDeviceTitle->SetText(bGamepad ? LOCTEXT("GamepadMode", "게임패드") : LOCTEXT("KeyboardMode", "키보드 & 마우스"));
	const ESlateVisibility GamepadOnly = bGamepad ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	const ESlateVisibility KeyboardOnly = bGamepad ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible;
	ControllerDiagram->SetVisibility(bGamepad ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (UWidget* DiagramBounds = ControllerDiagram->GetParent()) { DiagramBounds->SetVisibility(GamepadOnly); }
	KeyBindingsHeader->SetVisibility(KeyboardOnly);
	KeyBindingsList->SetVisibility(KeyboardOnly);
	const auto SetOptionVisibility = [this](UWidget* Control, const ESlateVisibility RowVisibility)
	{
		UWidget* Bounds = FindOptionWidget(FName(*(GetOptionName(Control).ToString() + TEXT("Bounds"))));
		if (Bounds) { Bounds->SetVisibility(RowVisibility); }
	};
	SetOptionVisibility(MouseSensitivity, KeyboardOnly);
	for (UWidget* Control : {static_cast<UWidget*>(GamepadSensitivity.Get()), static_cast<UWidget*>(GamepadDeadZone.Get()),
		static_cast<UWidget*>(VibrationEnabled.Get()), static_cast<UWidget*>(VibrationIntensity.Get())})
	{
		SetOptionVisibility(Control, GamepadOnly);
	}
	RefreshNavigation();
}

void UTerSettingsWidget::ShowDescription(const FText& Title, const FText& Text)
{
	DescriptionTitle->SetText(Title);
	DescriptionText->SetText(Text);
}

void UTerSettingsWidget::ShowCategoryDescription()
{
	ShowDescription(PageTitle->GetText(), CategoryDescription(CurrentTab));
}

void UTerSettingsWidget::ShowItemDescription(UWidget* Item)
{
	ShowBrightnessPanel(Item == Brightness);
	if (const UTerSettingsKeyBindButton* Binding = Cast<UTerSettingsKeyBindButton>(Item))
	{
		UpdateBindingDescription(Binding->ActionLabel, Binding->MappingName, Binding->bLocked);
		return;
	}
	if (Item == ControllerDiagram)
	{
		HandleDiagramSelected(ControllerDiagram->GetSelectedIndex());
		return;
	}
	ShowDescription(GetOptionLabel(Item), Item ? ItemDescription(GetOptionName(Item)) : FText());
}

void UTerSettingsWidget::UpdateBindingDescription(const FText& ActionLabel, const FName MappingName, const bool bLocked)
{
	const FText Title = ActionLabel.IsEmpty() ? LOCTEXT("BindingDetails", "키 설정") : ActionLabel;
	if (bLocked)
	{
		ShowDescription(Title, LOCTEXT("LockedBindingDescription", "캐릭터의 핵심 축 조작입니다. 플레이 안정성을 위해 이 항목은 변경할 수 없습니다."));
		return;
	}
	FText Description = CurrentInputType == ECommonInputType::Gamepad
		? LOCTEXT("GamepadBindingDescription", "선택하면 입력 대기 상태가 됩니다. 새 버튼을 누르면 즉시 저장되며, 다른 동작이 쓰던 버튼이면 두 동작의 버튼을 맞바꿉니다.")
		: LOCTEXT("GenericBindingDescription", "선택하면 입력 대기 상태가 됩니다. 새 키를 누르면 즉시 저장됩니다. 중복 또는 미할당 항목은 노란색으로 표시됩니다.");
	// The action's own text comes from the Input Action asset (Description > Action Description).
	const UEnhancedInputUserSettings* UserSettings = MappingName.IsNone() ? nullptr : GetInputUserSettings();
	if (const UInputAction* Action = UserSettings ? UserSettings->FindInputActionForMapping(MappingName) : nullptr;
		Action && !Action->ActionDescription.IsEmpty())
	{
		Description = FText::Format(LOCTEXT("ActionBindingDescription", "{0}\n\n{1}"), Action->ActionDescription, Description);
	}
	ShowDescription(Title, Description);
}

void UTerSettingsWidget::HandleDiagramSelected(const int32 BindingIndex)
{
	const TArray<FTerControllerBindingEntry>& Bindings = ControllerDiagram->GetBindings();
	if (!Bindings.IsValidIndex(BindingIndex) || FocusedWidget.Get() != ControllerDiagram) { return; }
	const FTerControllerBindingEntry& Entry = Bindings[BindingIndex];
	UpdateBindingDescription(Entry.Label, Entry.MappingName, Entry.bLocked);
}

void UTerSettingsWidget::HandleDiagramActivated(const int32 BindingIndex)
{
	const TArray<FTerControllerBindingEntry>& Bindings = ControllerDiagram->GetBindings();
	if (!Bindings.IsValidIndex(BindingIndex)) { return; }
	const FTerControllerBindingEntry& Entry = Bindings[BindingIndex];
	if (Entry.bLocked)
	{
		StatusText->SetText(LOCTEXT("LockedBindingTip", "필수 조작은 변경할 수 없습니다."));
		return;
	}
	BeginRebind(Entry.MappingName, Entry.MappingSlot, false, ControllerDiagram);
}

TArray<UWidget*> UTerSettingsWidget::GetFocusWidgetsForTab(const FName Tab) const
{
	if (Tab == TEXT("Language")) { return {Language}; }
	if (Tab == TEXT("Camera")) { return {InvertLookX, InvertLookY, LookSpeedX, LookSpeedY, CameraDefaultDistance, CameraCombatDistance, CameraZoomSpeed}; }
	if (Tab == TEXT("Screen")) { return {Brightness, Resolution, WindowMode, Monitor, VSync, GraphicsMode}; }
	if (Tab == TEXT("Audio"))
	{
		TArray<UWidget*> Items{MusicVolume, EffectsVolume, DialogueVolume, AudioOutput};
		if (MasterVolume) { Items.Insert(MasterVolume, 0); }
		return Items;
	}
	if (Tab == TEXT("Controls")) { return TArray<UWidget*>(ScrollFocusWidgets); }
	return {};
}

TArray<TArray<UWidget*>> UTerSettingsWidget::GetNavigationRows(const FName Tab) const
{
	TArray<TArray<UWidget*>> Rows;
	for (UWidget* Widget : GetFocusWidgetsForTab(Tab))
	{
		if (Cast<UTerSettingsKeyBindButton>(Widget) || !IsEffectivelyVisible(Widget)) { continue; }
		Rows.Add({Widget});
	}
	if (Tab == TEXT("Controls") && IsEffectivelyVisible(KeyBindingsList))
	{
		for (const TArray<TWeakObjectPtr<UWidget>>& KeyRow : KeyBindingRows)
		{
			TArray<UWidget*> Row;
			for (const TWeakObjectPtr<UWidget>& Button : KeyRow) { if (Button.IsValid()) { Row.Add(Button.Get()); } }
			if (!Row.IsEmpty()) { Rows.Add(MoveTemp(Row)); }
		}
	}
	return Rows;
}

void UTerSettingsWidget::RefreshNavigation()
{
	if (Tabs.IsEmpty()) { return; }
	const TArray<TArray<UWidget*>> Rows = GetNavigationRows(CurrentTab);
	// Categories: Up/Down wrap; Right enters the items (Accept does the same through the button click).
	for (int32 Index = 0; Index < Tabs.Num(); ++Index)
	{
		UButton* Tab = Tabs[Index];
		Tab->SetNavigationRuleExplicit(EUINavigation::Up, Tabs[(Index + Tabs.Num() - 1) % Tabs.Num()]);
		Tab->SetNavigationRuleExplicit(EUINavigation::Down, Tabs[(Index + 1) % Tabs.Num()]);
		Tab->SetNavigationRuleBase(EUINavigation::Left, EUINavigationRule::Stop);
		if (Rows.IsEmpty()) { Tab->SetNavigationRuleBase(EUINavigation::Right, EUINavigationRule::Stop); }
		else { Tab->SetNavigationRuleExplicit(EUINavigation::Right, Rows[0][0]); }
	}
	// Items: Up/Down wrap inside the category; Left/Right only move between the slots of a key binding row.
	for (int32 RowIndex = 0; RowIndex < Rows.Num(); ++RowIndex)
	{
		const TArray<UWidget*>& Row = Rows[RowIndex];
		const TArray<UWidget*>& Above = Rows[(RowIndex + Rows.Num() - 1) % Rows.Num()];
		const TArray<UWidget*>& Below = Rows[(RowIndex + 1) % Rows.Num()];
		for (int32 Column = 0; Column < Row.Num(); ++Column)
		{
			UWidget* Widget = Row[Column];
			Widget->SetNavigationRuleExplicit(EUINavigation::Up, Above[FMath::Min(Column, Above.Num() - 1)]);
			Widget->SetNavigationRuleExplicit(EUINavigation::Down, Below[FMath::Min(Column, Below.Num() - 1)]);
			if (Column > 0) { Widget->SetNavigationRuleExplicit(EUINavigation::Left, Row[Column - 1]); }
			else { Widget->SetNavigationRuleBase(EUINavigation::Left, EUINavigationRule::Stop); }
			if (Column + 1 < Row.Num()) { Widget->SetNavigationRuleExplicit(EUINavigation::Right, Row[Column + 1]); }
			else { Widget->SetNavigationRuleBase(EUINavigation::Right, EUINavigationRule::Stop); }
		}
	}
}

void UTerSettingsWidget::FocusCategories()
{
	FocusColumn = EFocusColumn::Categories;
	if (UButton* Tab = GetTabButton(CurrentTab); Tab && GetOwningPlayer()) { Tab->SetUserFocus(GetOwningPlayer()); }
	ShowBrightnessPanel(false);
	ShowCategoryDescription();
	StyleCategories();
}

void UTerSettingsWidget::FocusItems()
{
	const TArray<TArray<UWidget*>> Rows = GetNavigationRows(CurrentTab);
	if (Rows.IsEmpty()) { return; }
	FocusColumn = EFocusColumn::Items;
	UWidget* Target = Rows[0][0];
	if (UWidget* Last = LastFocusedItem.Get(); Last && Rows.ContainsByPredicate([Last](const TArray<UWidget*>& Row) { return Row.Contains(Last); }))
	{
		Target = Last;
	}
	if (GetOwningPlayer()) { Target->SetUserFocus(GetOwningPlayer()); }
}

void UTerSettingsWidget::TrackFocus()
{
	APlayerController* PlayerController = GetOwningPlayer();
	if (!PlayerController) { return; }
	UWidget* Current = nullptr;
	for (UButton* Tab : Tabs) { if (Tab->HasUserFocus(PlayerController)) { Current = Tab; break; } }
	const TArray<UWidget*> Items = GetFocusWidgetsForTab(CurrentTab);
	if (!Current) { for (UWidget* Item : Items) { if (Item && Item->HasUserFocus(PlayerController)) { Current = Item; break; } } }
	if (!Current) { for (UTerSettingsPopupOption* Option : PopupOptions) { if (Option->HasUserFocus(PlayerController)) { Current = Option; break; } } }
	if (!Current) { for (UButton* Button : {ConfirmButton.Get(), RevertButton.Get()}) { if (Button->HasUserFocus(PlayerController)) { Current = Button; break; } } }
	UWidget* Previous = FocusedWidget.Get();
	if (Current == Previous) { return; }
	FocusedWidget = Current;
	if (Previous) { StyleItem(Previous, false); }
	if (!Current) { return; }

	if (const int32 TabIndex = Tabs.IndexOfByKey(Cast<UButton>(Current)); TabIndex != INDEX_NONE)
	{
		FocusColumn = EFocusColumn::Categories;
		if (GetTabNames()[TabIndex] != CurrentTab) { SelectTab(GetTabNames()[TabIndex]); }
		ShowBrightnessPanel(false);
		ShowCategoryDescription();
		StyleCategories();
		return;
	}
	if (Current == ConfirmButton || Current == RevertButton)
	{
		StyleItem(Current, true);
		return;
	}
	if (Cast<UTerSettingsPopupOption>(Current))
	{
		FocusColumn = EFocusColumn::Popup;
		StyleItem(Current, true);
		ChoicePopupScroll->ScrollWidgetIntoView(Current, true, EDescendantScrollDestination::IntoView, 8.f);
		return;
	}
	FocusColumn = EFocusColumn::Items;
	if (Current == ControllerDiagram)
	{
		// Entering the picture from the row above starts at its first label; wrapping in from below starts at the last.
		const TArray<TArray<UWidget*>> Rows = GetNavigationRows(CurrentTab);
		const int32 DiagramRow = Rows.IndexOfByPredicate([this](const TArray<UWidget*>& Row) { return Row.Contains(ControllerDiagram.Get()); });
		const int32 PreviousRow = Rows.IndexOfByPredicate([Previous](const TArray<UWidget*>& Row) { return Previous && Row.Contains(Previous); });
		if (PreviousRow != INDEX_NONE && PreviousRow < DiagramRow) { ControllerDiagram->SelectFirst(); }
		else if (PreviousRow != INDEX_NONE) { ControllerDiagram->SelectLast(); }
	}
	LastFocusedItem = Current;
	StyleItem(Current, true);
	StyleCategories();
	SettingsScroll->ScrollWidgetIntoView(Current, true, EDescendantScrollDestination::IntoView, 24.f);
	ShowItemDescription(Current);
}

void UTerSettingsWidget::OpenChoicePopup(UTerSettingsChoiceButton* Owner)
{
	if (!Owner || !WidgetTree || bAwaitingConfirmation || bAwaitingRebind || Owner->GetOptionCount() == 0) { return; }
	PopupOwner = Owner;
	ChoicePopupList->ClearChildren();
	PopupOptions.Reset();
	ChoicePopupTitle->SetText(GetOptionLabel(Owner));
	FSlateFontInfo OptionFont = PageTitle->GetFont(); OptionFont.Size = 20;
	UTerUISkinStyle* OptionRowStyle = UTerUIStyleSettings::Get().OptionRowStyle.Get();
	for (int32 Index = 0; Index < Owner->GetOptionCount(); ++Index)
	{
		UTerSettingsPopupOption* Option = WidgetTree->ConstructWidget<UTerSettingsPopupOption>();
		Option->OptionIndex = Index;
		Option->OnPicked.AddUObject(this, &ThisClass::HandlePopupOptionPicked);
		UTerUIButtonSkin::Wrap(Option, OptionRowStyle, FText::FromString(Owner->GetOptions()[Index]));
		USizeBox* Bounds = WidgetTree->ConstructWidget<USizeBox>(); Bounds->SetHeightOverride(56.f); Bounds->AddChild(Option);
		ChoicePopupList->AddChildToVerticalBox(Bounds)->SetPadding(FMargin(0.f, 4.f));
		PopupOptions.Add(Option);
		StyleItem(Option, false);
	}
	// Up/Down wrap inside the popup; Left/Right never leave it.
	for (int32 Index = 0; Index < PopupOptions.Num(); ++Index)
	{
		UTerSettingsPopupOption* Option = PopupOptions[Index];
		Option->SetNavigationRuleExplicit(EUINavigation::Up, PopupOptions[(Index + PopupOptions.Num() - 1) % PopupOptions.Num()]);
		Option->SetNavigationRuleExplicit(EUINavigation::Down, PopupOptions[(Index + 1) % PopupOptions.Num()]);
		Option->SetNavigationRuleBase(EUINavigation::Left, EUINavigationRule::Stop);
		Option->SetNavigationRuleBase(EUINavigation::Right, EUINavigationRule::Stop);
	}
	ChoicePopup->SetVisibility(ESlateVisibility::Visible);
	FocusColumn = EFocusColumn::Popup;
	ShowItemDescription(Owner);
	if (UWidget* Target = NativeGetDesiredFocusTarget(); Target && GetOwningPlayer()) { Target->SetUserFocus(GetOwningPlayer()); }
}

void UTerSettingsWidget::CloseChoicePopup(const int32 PickedIndex)
{
	if (!IsChoicePopupOpen()) { return; }
	UTerSettingsChoiceButton* Owner = PopupOwner;
	PopupOwner = nullptr;
	ChoicePopup->SetVisibility(ESlateVisibility::Collapsed);
	ChoicePopupList->ClearChildren();
	PopupOptions.Reset();
	FocusColumn = EFocusColumn::Items;
	if (!Owner) { return; }
	// Restore focus first: a display change below moves it to the keep/revert buttons.
	if (GetOwningPlayer()) { Owner->SetUserFocus(GetOwningPlayer()); }
	if (PickedIndex != INDEX_NONE) { Owner->CommitSelection(PickedIndex); }
}

void UTerSettingsWidget::RequestReset(const bool bAllCategories)
{
	if (bAwaitingConfirmation || bAwaitingRebind || IsChoicePopupOpen() || ResetDialog) { return; }
	if (!bAllCategories && GetFocusWidgetsForTab(CurrentTab).IsEmpty())
	{
		StatusText->SetText(LOCTEXT("NothingToReset", "이 카테고리에는 초기화할 항목이 없습니다."));
		return;
	}
	UTerUIManagerSubsystem* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!Manager || !ConfirmDialogClass) { StatusText->SetText(LOCTEXT("NoResetDialog", "초기화 확인 창을 열 수 없습니다.")); return; }
	ResetDialog = Cast<UTerConfirmDialogWidget>(Manager->PushWidgetForPlayer(GetOwningLocalPlayer(), UITags::UI_Layer_Modal, ConfirmDialogClass));
	if (!ResetDialog) { StatusText->SetText(LOCTEXT("NoResetDialog", "초기화 확인 창을 열 수 없습니다.")); return; }
	bPendingResetAll = bAllCategories;
	FTerUIDialogDescriptor Descriptor;
	Descriptor.Header = bAllCategories ? LOCTEXT("ResetAllHeader", "전체 초기화") : LOCTEXT("ResetCategoryHeader", "카테고리 초기화");
	Descriptor.Body = bAllCategories
		? LOCTEXT("ResetAllBody", "모든 설정과 키 설정을 기본값으로 되돌립니다. 계속할까요?")
		: FText::Format(LOCTEXT("ResetCategoryBody", "{0} 설정을 기본값으로 되돌립니다. 계속할까요?"), PageTitle->GetText());
	Descriptor.ConfirmText = LOCTEXT("ResetConfirm", "초기화");
	Descriptor.CancelText = LOCTEXT("ResetCancel", "취소");
	ResetDialog->SetupDialog(Descriptor);
	ResetDialog->OnDialogClosed.AddUniqueDynamic(this, &ThisClass::HandleResetDialogClosed);
}

void UTerSettingsWidget::HandleResetDialogClosed(const ETerUIDialogResult Result)
{
	if (ResetDialog) { ResetDialog->OnDialogClosed.RemoveDynamic(this, &ThisClass::HandleResetDialogClosed); }
	ResetDialog = nullptr;
	if (Result == ETerUIDialogResult::Confirmed) { ResetToDefaults(bPendingResetAll); }
}

void UTerSettingsWidget::ResetToDefaults(const bool bAllCategories)
{
	if (bAwaitingConfirmation) { return; }
	const auto Includes = [this, bAllCategories](const TCHAR* Tab) { return bAllCategories || CurrentTab == FName(Tab); };
	{
		TGuardValue<bool> RefreshGuard(bRefreshing, true);
		if (Includes(TEXT("Language")))
		{
			// Default language follows the operating system, like a first launch.
			const FString SystemCulture = FInternationalization::Get().GetDefaultCulture()->GetName();
			const int32 Index = LanguageCultures.IndexOfByPredicate([&SystemCulture](const FString& Culture) { return SystemCulture.StartsWith(Culture); });
			Language->SetSelectedIndex(FMath::Max(0, Index));
		}
		if (Includes(TEXT("Camera")))
		{
			InvertLookX->SetIsChecked(false); InvertLookY->SetIsChecked(false);
			for (auto* Slider : {LookSpeedX.Get(), LookSpeedY.Get(), CameraDefaultDistance.Get(), CameraCombatDistance.Get(), CameraZoomSpeed.Get()}) { Slider->SetValue(1.f); }
		}
		if (Includes(TEXT("Screen")))
		{
			Brightness->SetValue(2.2f);
			WindowMode->SetSelectedIndex(1); VSync->SetIsChecked(false);
			if (auto* Settings = GetSettings()) { const int32 Index = Resolutions.IndexOfByKey(Settings->GetDesktopResolution()); if (Index != INDEX_NONE) { Resolution->SetSelectedIndex(Index); } }
			GraphicsMode->SetSelectedIndex(static_cast<int32>(ETerGraphicsMode::High));
			UTerGameUserSettings::ApplyDisplayGamma(Brightness->GetValue());
		}
		if (Includes(TEXT("Audio")))
		{
			for (auto* Slider : {MusicVolume.Get(), EffectsVolume.Get(), DialogueVolume.Get()}) { Slider->SetValue(1.f); }
			if (MasterVolume) { MasterVolume->SetValue(1.f); }
			AudioOutput->SetSelectedIndex(0);
		}
		if (Includes(TEXT("Controls")))
		{
			MouseSensitivity->SetValue(1.f); GamepadSensitivity->SetValue(1.f); GamepadDeadZone->SetValue(0.15f);
			VibrationEnabled->SetIsChecked(true); VibrationIntensity->SetValue(1.f);
		}
	}
	if (Includes(TEXT("Controls")))
	{
		if (UEnhancedInputUserSettings* UserSettings = GetInputUserSettings())
		{
			FGameplayTagContainer FailureReason;
			UserSettings->ResetKeyProfileIdToDefault(UserSettings->GetActiveKeyProfileId(), FailureReason);
			UserSettings->ApplySettings(); UserSettings->SaveSettings();
		}
		SyncKeyBindingRows();
		RefreshNavigation();
	}
	UpdateSliderLabels();
	ApplyChanges();
	if (!bAwaitingConfirmation)
	{
		StatusText->SetText(bAllCategories ? LOCTEXT("ResetAllDone", "모든 설정을 기본값으로 되돌렸습니다.")
			: FText::Format(LOCTEXT("ResetCategoryDone", "{0} 설정을 기본값으로 되돌렸습니다."), PageTitle->GetText()));
	}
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
	if (Slider == Brightness) { ShowBrightnessPanel((bActive || FocusedWidget.Get() == Brightness) && CurrentTab == TEXT("Screen")); }
}

void UTerSettingsWidget::OnBrightnessValue(const float Value)
{
	UTerGameUserSettings::ApplyDisplayGamma(Value);
	UpdateSliderLabels(); ApplyChanges();
}

void UTerSettingsWidget::OnRebindRequested(UTerSettingsKeyBindButton* Button)
{
	if (Button) { BeginRebind(Button->MappingName, Button->MappingSlot, Button->bLocked, Button); }
}

void UTerSettingsWidget::BeginRebind(const FName MappingName, const int32 MappingSlot, const bool bLocked, UWidget* ReturnFocus)
{
	if (bLocked || bAwaitingConfirmation) { return; }
	bAwaitingRebind = true;
	RebindMappingName = MappingName;
	RebindSlot = MappingSlot;
	RebindReturnFocus = ReturnFocus;
	CapturedRebindKeys.Reset();
	UpdateRebindPrompt();
	ShowRebindModal(true);
	StatusText->SetText(LOCTEXT("AwaitingRebind", "입력 대기 중"));
	SetUserFocus(GetOwningPlayer());
	if (FSlateApplication::IsInitialized() && !RebindCaptureProcessor.IsValid())
	{
		RebindCaptureProcessor = MakeShared<FTerRebindCaptureProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(RebindCaptureProcessor, EInputPreProcessorType::PreEngine);
	}
}

void UTerSettingsWidget::EndRebindCapture()
{
	bAwaitingRebind = false;
	CapturedRebindKeys.Reset();
	if (RebindCaptureProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(RebindCaptureProcessor);
	}
	RebindCaptureProcessor.Reset();
}

void UTerSettingsWidget::CancelRebind()
{
	if (!bAwaitingRebind) { return; }
	EndRebindCapture();
	if (UWidget* ReturnFocus = RebindReturnFocus.Get()) { ReturnFocus->SetUserFocus(GetOwningPlayer()); }
	ShowRebindModal(false); StatusText->SetText(LOCTEXT("RebindCancelled", "키 변경을 취소했습니다."));
}

void UTerSettingsWidget::UpdateRebindPrompt()
{
	RebindModalPrompt->SetText(CurrentInputType == ECommonInputType::Gamepad
		? LOCTEXT("AwaitingGamepadRebind", "버튼을 누르세요")
		: LOCTEXT("AwaitingKeyboardRebind", "키를 누르세요"));
}

void UTerSettingsWidget::ApplyChanges()
{
	auto* Settings = GetSettings();
	if (bRefreshing || !Settings || bAwaitingConfirmation || !Resolutions.IsValidIndex(Resolution->GetSelectedIndex())) { return; }
	PreviousResolution = Settings->GetScreenResolution(); PreviousMode = Settings->GetFullscreenMode(); PreviousMonitorIndex = Settings->MonitorIndex;
	Settings->SetScreenResolution(Resolutions[Resolution->GetSelectedIndex()]); Settings->SetFullscreenMode(static_cast<EWindowMode::Type>(WindowMode->GetSelectedIndex()));
	// Only an explicit monitor choice is stored; the unset default keeps the OS placement.
	if (Monitor->GetSelectedIndex() != LoadedMonitorOption && MonitorIndices.IsValidIndex(Monitor->GetSelectedIndex()))
	{
		Settings->MonitorIndex = MonitorIndices[Monitor->GetSelectedIndex()];
	}
	const bool bMonitorChanged = PreviousMonitorIndex != Settings->MonitorIndex;
	const bool bDisplayChanged = PreviousResolution != Settings->GetScreenResolution() || PreviousMode != Settings->GetFullscreenMode() || bMonitorChanged;
	// Re-applying the same preset would reset individual scalability values, so only a new choice is applied.
	const ETerGraphicsMode SelectedMode = static_cast<ETerGraphicsMode>(GraphicsMode->GetSelectedIndex());
	if (SelectedMode != Settings->GraphicsMode)
	{
		if (SelectedMode != ETerGraphicsMode::Custom) { Settings->ApplyGraphicsMode(SelectedMode); } else { Settings->GraphicsMode = SelectedMode; }
	}
	Settings->SetVSyncEnabled(VSync->IsChecked());

	// Only sliders the player moved overwrite their setting, so unaligned saved values are not snapped to a step.
	const auto Commit = [](const UTerStepSlider* Slider, float& Target) { if (Slider->ValueToStep(Target) != Slider->GetStep()) { Target = Slider->GetValue(); } };
	Commit(Brightness, Settings->Brightness);
	if (MasterVolume) { Commit(MasterVolume, Settings->MasterVolume); }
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
		&& !UTerPIESettingsSubsystem::GetGameCulture(this).StartsWith(LanguageCultures[Language->GetSelectedIndex()]))
	{
		UTerPIESettingsSubsystem::ApplyGameCulture(this, LanguageCultures[Language->GetSelectedIndex()]);
	}

	Settings->ApplyNonResolutionSettings(); Settings->ApplyAudioSettings(GetWorld());
	const bool bPIE = GetWorld() && GetWorld()->WorldType == EWorldType::PIE;
	if (bDisplayChanged && !bPIE)
	{
		if (bMonitorChanged) { Settings->ApplyMonitorSelection(); }
		Settings->ApplyResolutionSettings(false);
		// Persist only confirmed display values until the user accepts the new mode.
		// A crash or forced close during confirmation must not retain an unusable resolution.
		const FIntPoint RequestedResolution = Settings->GetScreenResolution(); const auto RequestedMode = Settings->GetFullscreenMode();
		const int32 RequestedMonitor = Settings->MonitorIndex;
		Settings->SetScreenResolution(PreviousResolution); Settings->SetFullscreenMode(PreviousMode); Settings->MonitorIndex = PreviousMonitorIndex; Settings->SaveSettings();
		Settings->SetScreenResolution(RequestedResolution); Settings->SetFullscreenMode(RequestedMode); Settings->MonitorIndex = RequestedMonitor;
		SecondsRemaining = 15; ShowConfirmation(true);
		StatusText->SetText(LOCTEXT("ConfirmDisplay", "화면 변경을 유지할까요? 15초 후 자동으로 되돌립니다."));
		GetWorld()->GetTimerManager().SetTimer(ConfirmationTimer, this, &ThisClass::TickConfirmation, 1.f, true);
		if (GetOwningPlayer()) { ConfirmButton->SetUserFocus(GetOwningPlayer()); }
		return;
	}
	if (!bPIE) { Settings->ConfirmVideoMode(); }
	Settings->SaveSettings();
	StatusText->SetText(bPIE && bDisplayChanged ? LOCTEXT("PIEDisplay", "저장했습니다. 해상도·창 모드·모니터는 독립 실행 게임에서 적용됩니다.") : FText());
}

void UTerSettingsWidget::ShowConfirmation(bool bVisible)
{
	bAwaitingConfirmation = bVisible;
	ConfirmButton->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	RevertButton->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (auto* Bounds = ConfirmButton->GetParent()) { Bounds->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed); }
	if (auto* Bounds = RevertButton->GetParent()) { Bounds->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed); }
	SettingsPages->SetIsEnabled(!bVisible);
	for (UTerKeyHintWidget* Hint : {ResetAllHint.Get(), ResetHint.Get()}) { Hint->SetIsEnabled(!bVisible); }
	for (UButton* Tab : Tabs) { Tab->SetIsEnabled(!bVisible); }
}
void UTerSettingsWidget::TickConfirmation()
{
	if (--SecondsRemaining <= 0) { RevertDisplay(); return; }
	StatusText->SetText(FText::Format(LOCTEXT("DisplayCountdown", "화면 변경을 유지할까요? {0}초 후 되돌립니다."), SecondsRemaining));
}
// --- 하단 결정 버튼은 화면 확인 또는 현재 포커스 항목의 선택을 실행한다.
void UTerSettingsWidget::HandleKeyHintConfirm()
{
	if (!IsActivated() || bAwaitingRebind || ResetDialog)
	{
		return;
	}
	if (bAwaitingConfirmation)
	{
		ConfirmDisplay();
		return;
	}
	if (!IsChoicePopupOpen() && FocusColumn == EFocusColumn::Categories)
	{
		FocusItems();
		return;
	}
	UWidget* Target = IsChoicePopupOpen() ? FocusedWidget.Get() : NativeGetDesiredFocusTarget();
	if (!Target || !Target->GetIsEnabled())
	{
		return;
	}
	if (UTerSettingsOptionRow* Row = FindOptionRow(Target))
	{
		SelectOptionRow(Row);
	}
	if (UButton* Button = Cast<UButton>(Target))
	{
		Button->OnClicked.Broadcast();
	}
	else if (UCheckBox* Toggle = Cast<UCheckBox>(Target))
	{
		const bool bChecked = !Toggle->IsChecked();
		Toggle->SetIsChecked(bChecked);
		Toggle->OnCheckStateChanged.Broadcast(bChecked);
	}
}

void UTerSettingsWidget::ConfirmDisplay()
{
	if (!bAwaitingConfirmation) { return; }
	GetWorld()->GetTimerManager().ClearTimer(ConfirmationTimer); ShowConfirmation(false);
	if (auto* Settings = GetSettings()) { Settings->ConfirmVideoMode(); Settings->SaveSettings(); }
	StatusText->SetText(LOCTEXT("DisplayConfirmed", "화면 설정을 저장했습니다."));
	FocusItems();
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
	LoadValues(); StatusText->SetText(LOCTEXT("DisplayReverted", "이전 화면 설정으로 되돌렸습니다."));
	FocusItems();
}
void UTerSettingsWidget::CloseSettings()
{
	// Values are already saved; only an unconfirmed display change is rolled back.
	RevertDisplay();
	CloseChoicePopup(INDEX_NONE);
	DeactivateWidget(); OnClosed.Broadcast();
}
void UTerSettingsWidget::NativeDestruct()
{
	if (!bOptionWidgetsBound)
	{
		Super::NativeDestruct();
		return;
	}
	SelectOptionRow(nullptr);
	ResetAllHint->OnClicked.RemoveDynamic(this, &ThisClass::OnResetAllClicked);
	ResetHint->OnClicked.RemoveDynamic(this, &ThisClass::OnResetCategoryClicked);
	BackHint->OnClicked.RemoveDynamic(this, &ThisClass::OnBackClicked);
	ConfirmHint->OnClicked.RemoveDynamic(this, &ThisClass::HandleKeyHintConfirm);
	if (RebindCancelHint)
	{
		RebindCancelHint->OnClicked.RemoveDynamic(this, &ThisClass::CancelRebind);
	}
	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (UCommonInputSubsystem* CommonInput = UCommonInputSubsystem::Get(LocalPlayer))
		{ CommonInput->OnInputMethodChangedNative.RemoveAll(this); }
	}
	if (ResetDialog)
	{
		ResetDialog->OnDialogClosed.RemoveDynamic(this, &ThisClass::HandleResetDialogClosed);
		ResetDialog->DeactivateWidget();
		ResetDialog = nullptr;
	}
	Brightness->OnInteractionChanged.RemoveAll(this);
	EndRebindCapture(); CloseChoicePopup(INDEX_NONE); RevertDisplay();
	FocusedWidget.Reset(); LastFocusedItem.Reset();
	Super::NativeDestruct();
}
void UTerSettingsWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (bOptionWidgetsBound) { TrackFocus(); }
}
UWidget* UTerSettingsWidget::NativeGetDesiredFocusTarget() const
{
	if (IsChoicePopupOpen() && !PopupOptions.IsEmpty())
	{
		for (UTerSettingsPopupOption* Option : PopupOptions)
		{
			if (PopupOwner && Option->OptionIndex == PopupOwner->GetSelectedIndex()) { return Option; }
		}
		return PopupOptions[0];
	}
	if (bAwaitingConfirmation) { return ConfirmButton; }
	if (FocusColumn == EFocusColumn::Items)
	{
		const TArray<TArray<UWidget*>> Rows = GetNavigationRows(CurrentTab);
		UWidget* Last = LastFocusedItem.Get();
		if (Last && Rows.ContainsByPredicate([Last](const TArray<UWidget*>& Row) { return Row.Contains(Last); })) { return Last; }
		if (!Rows.IsEmpty()) { return Rows[0][0]; }
	}
	return GetTabButton(CurrentTab);
}
bool UTerSettingsWidget::HandleBackStep()
{
	if (bAwaitingRebind) { CancelRebind(); return true; }
	if (IsChoicePopupOpen()) { CloseChoicePopup(INDEX_NONE); return true; }
	if (bAwaitingConfirmation) { RevertDisplay(); return true; }
	if (FocusColumn != EFocusColumn::Categories) { FocusCategories(); return true; }
	CloseSettings(); return true;
}
bool UTerSettingsWidget::NativeOnHandleBackAction()
{
	return HandleBackStep();
}
FReply UTerSettingsWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	return HandleRebindKeyDown(Event) ? FReply::Handled() : Super::NativeOnPreviewKeyDown(Geometry, Event);
}

bool UTerSettingsWidget::HandleRebindKeyDown(const FKeyEvent& Event)
{
	if (!bAwaitingRebind) { return false; }
	const FKey NewKey = Event.GetKey();
	if (!NewKey.IsValid() || NewKey.IsAxis1D() || NewKey.IsAxis2D() || NewKey.IsAxis3D()) { return false; }
	CapturedRebindKeys.Add(NewKey);
	if (Event.IsRepeat()) { return true; }
	if (IsBackKey(NewKey)) { CancelRebind(); return true; }
	const bool bExpectedGamepad = CurrentInputType == ECommonInputType::Gamepad;
	if (NewKey.IsGamepadKey() != bExpectedGamepad)
	{
		ShowRebindModal(true, bExpectedGamepad ? LOCTEXT("NeedGamepadKey", "게임패드 버튼을 입력하세요.") : LOCTEXT("NeedKeyboardKey", "키보드 또는 마우스 입력을 사용하세요."));
		return true;
	}
	CommitRebind(NewKey);
	return true;
}

bool UTerSettingsWidget::HandleRebindKeyUp(const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (!bAwaitingRebind || !CapturedRebindKeys.Contains(Key)) { return false; }
	CapturedRebindKeys.Remove(Key);
	return true;
}

FReply UTerSettingsWidget::CommitRebind(const FKey NewKey)
{
	if (!bAwaitingRebind) { return FReply::Handled(); }
	const bool bGamepad = CurrentInputType == ECommonInputType::Gamepad;
	UEnhancedInputUserSettings* UserSettings = GetInputUserSettings();
	const UEnhancedPlayerMappableKeyProfile* Profile = UserSettings ? UserSettings->GetActiveKeyProfile() : nullptr;
	if (!Profile)
	{
		ShowRebindModal(true, LOCTEXT("RebindProfileMissing", "입력 프로필을 불러올 수 없습니다."));
		return FReply::Handled();
	}
	FKey OwnKey;
	const FPlayerKeyMapping* Conflict = nullptr;
	for (const TPair<FName, FKeyMappingRow>& Row : Profile->GetPlayerMappingRows())
	{
		for (const FPlayerKeyMapping& Mapping : Row.Value.Mappings)
		{
			const FKey ExistingKey = Mapping.GetCurrentKey().IsValid() ? Mapping.GetCurrentKey() : Mapping.GetDefaultKey();
			if (Mapping.GetMappingName() == RebindMappingName && static_cast<int32>(Mapping.GetSlot()) == RebindSlot)
			{
				OwnKey = ExistingKey;
				continue;
			}
			if (!Conflict && ExistingKey.IsValid() && ExistingKey.IsGamepadKey() == bGamepad && ExistingKey == NewKey) { Conflict = &Mapping; }
		}
	}
	// Keyboard keep rejects duplicates. A gamepad has few buttons, so a plain button swaps with the action using it.
	const bool bSwap = Conflict && bGamepad && OwnKey.IsValid() && OwnKey != NewKey;
	if (Conflict && !bSwap && OwnKey != NewKey)
	{
		const FText Error = FText::Format(LOCTEXT("RebindConflict", "{0} 입력은 이미 다른 슬롯에 사용 중입니다."), NewKey.GetDisplayName());
		ShowRebindModal(true, Error); StatusText->SetText(Error);
		return FReply::Handled();
	}
	const FText ConflictName = Conflict ? Conflict->GetDisplayName() : FText();
	const FName ConflictMappingName = Conflict ? Conflict->GetMappingName() : NAME_None;
	FGameplayTagContainer FailureReason;
	if (bSwap)
	{
		FMapPlayerKeyArgs SwapArgs; SwapArgs.MappingName = Conflict->GetMappingName(); SwapArgs.Slot = Conflict->GetSlot();
		SwapArgs.NewKey = OwnKey; SwapArgs.bCreateMatchingSlotIfNeeded = true;
		UserSettings->MapPlayerKey(SwapArgs, FailureReason);
	}
	FMapPlayerKeyArgs Args; Args.MappingName = RebindMappingName;
	Args.Slot = static_cast<EPlayerMappableKeySlot>(RebindSlot);
	Args.NewKey = NewKey;
	Args.bCreateMatchingSlotIfNeeded = true;
	if (FailureReason.IsEmpty()) { UserSettings->MapPlayerKey(Args, FailureReason); }
	if (!FailureReason.IsEmpty())
	{
		ShowRebindModal(true, LOCTEXT("RebindFailed", "이 입력으로 변경할 수 없습니다."));
		StatusText->SetText(LOCTEXT("RebindFailed", "이 입력으로 변경할 수 없습니다.")); return FReply::Handled();
	}
	UserSettings->ApplySettings(); UserSettings->SaveSettings();
	EndRebindCapture();
	ShowRebindModal(false);
	if (!RefreshKeyBindingRows(Args.MappingName, ConflictMappingName)) { SyncKeyBindingRows(); }
	RefreshNavigation();
	UWidget* FocusTarget = bGamepad ? static_cast<UWidget*>(ControllerDiagram.Get()) : nullptr;
	for (UWidget* Widget : ScrollFocusWidgets)
	{
		if (UTerSettingsKeyBindButton* Binding = Cast<UTerSettingsKeyBindButton>(Widget);
			Binding && Binding->MappingName == Args.MappingName && Binding->MappingSlot == static_cast<int32>(Args.Slot))
		{ FocusTarget = Binding; break; }
	}
	if (FocusTarget && GetOwningPlayer()) { FocusTarget->SetUserFocus(GetOwningPlayer()); }
	FocusedWidget.Reset();
	StatusText->SetText(bSwap ? FText::Format(LOCTEXT("RebindSwapped", "{0} 동작과 버튼을 맞바꾸고 저장했습니다."), ConflictName)
		: LOCTEXT("RebindSaved", "키 설정을 변경하고 저장했습니다."));
	return FReply::Handled();
}
FReply UTerSettingsWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Gamepad_Special_Right)
	{
		if (ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()); PlayerController && PlayerController->IsPauseMenuOpen())
		{
			PlayerController->ClosePauseMenu();
			return FReply::Handled();
		}
	}
	if (IsBackKey(Key)) { if (!Event.IsRepeat()) { HandleBackStep(); } return FReply::Handled(); }
	if (!IsChoicePopupOpen() && !Event.IsRepeat())
	{
		if (Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Left) { RequestReset(true); return FReply::Handled(); }
		if (Key == EKeys::R || Key == EKeys::Gamepad_FaceButton_Top) { RequestReset(false); return FReply::Handled(); }
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}
FReply UTerSettingsWidget::NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event)
{
	return HandleRebindKeyUp(Event) ? FReply::Handled() : Super::NativeOnKeyUp(Geometry, Event);
}

UTerMainMenuWidget::UTerMainMenuWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{ InputConfig = ETerUIWidgetInputMode::Menu; SetIsFocusable(true); }
void UTerMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	StartButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::StartGame); SettingsButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenSettings);
	ExitButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::ExitGame);
	// Focus wraps between the first and last menu entry, like the options categories.
	StartButton->GetButton()->SetNavigationRuleExplicit(EUINavigation::Up, ExitButton->GetButton());
	ExitButton->GetButton()->SetNavigationRuleExplicit(EUINavigation::Down, StartButton->GetButton());
}
UWidget* UTerMainMenuWidget::NativeGetDesiredFocusTarget() const
{
	// Keep the focused entry when CommonUI refocuses on an input method change (see UTerPauseMenuWidget).
	if (APlayerController* PlayerController = GetOwningPlayer())
	{
		for (UButton* Button : {StartButton->GetButton(), SettingsButton->GetButton(), ExitButton->GetButton()})
		{
			if (Button && Button->HasUserFocus(PlayerController)) { return Button; }
		}
	}
	return StartButton->GetButton();
}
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
	const auto TryStartNewGame = [this]()
	{
		UGameInstance* GameInstance = GetGameInstance();
		UTerGlobalWorldProgressSubsystem* Progress = GameInstance ? GameInstance->GetSubsystem<UTerGlobalWorldProgressSubsystem>() : nullptr;
		if (Progress && Progress->StartNewGame()) return true;
		MenuStatus->SetText(LOCTEXT("NewGameBusy", "저장·불러오기 중에는 새 게임을 시작할 수 없습니다."));
		return false;
	};
	if (bStartInCurrentLevel)
	{
		if (!TryStartNewGame()) return;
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
	if (!TryStartNewGame()) { StartButton->SetIsEnabled(true); return; }
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TSoftObjectPtr<UWorld>(Map), true, Options);
}
void UTerMainMenuWidget::ExitGame()
{ UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false); }

#undef LOCTEXT_NAMESPACE
