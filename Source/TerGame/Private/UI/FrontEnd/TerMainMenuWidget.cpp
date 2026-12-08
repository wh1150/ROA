#include "UI/FrontEnd/TerMainMenuWidget.h"

#include "UI/FrontEnd/TerGameUserSettings.h"
#include "UI/FrontEnd/TerConfirmDialogWidget.h"
#include "UI/FrontEnd/TerControllerDiagramWidget.h"
#include "UI/Style/TerUIPanelFrame.h"
#include "UI/Style/TerUISkinWidget.h"
#include "UI/Style/TerUIStyleSettings.h"
#include "UI/Style/TerUIPalette.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/FrontEnd/TerMenuTabWidget.h"
#include "UI/FrontEnd/TerSettingsKeyBindingRow.h"
#include "UI/FrontEnd/TerStepSlider.h"
#include "CommonInputSubsystem.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/NamedSlot.h"
#include "Components/Overlay.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/DynamicEntryBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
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
#include "World/Progress/TerWorldProgressTags.h"
#include "Misc/PackageName.h"
#include "World/Rest/TerRestCatalogSubsystem.h"
#include "World/Rest/TerRestCatalog.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveSectionSerialization.h"

#include "Player/Input/TerUIInput.h"
#include "Player/TerPlayerTags.h"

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
	OnRebindRequested.Broadcast(this);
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


	// --- 위젯 트리를 패널 슬롯 순서대로 순회해 탐색 순서를 구한다.
	void CollectLayoutOrder(const UWidget* Widget, TMap<const UWidget*, int32>& Order)
	{
		if (!Widget || Order.Contains(Widget)) { return; }
		Order.Add(Widget, Order.Num());
		if (const UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
			{
				CollectLayoutOrder(Panel->GetChildAt(Index), Order);
			}
		}
		else if (const UUserWidget* UserWidget = Cast<UUserWidget>(Widget))
		{
			CollectLayoutOrder(UserWidget->GetRootWidget(), Order);
		}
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
		if (Tab == TEXT("Controls")) { return LOCTEXT("ControlsCategoryDesc", "감도, 진동과 키 설정을 변경합니다. 키 목록은 현재 사용 중인 입력 장치(키보드·마우스 또는 게임패드)의 키를 보여 줍니다."); }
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
			{TEXT("LockOnMouseSwitchMode"), LOCTEXT("LockOnMouseSwitchModeDesc", "락온 대상을 마우스 이동 또는 휠로 전환합니다. 마우스 휠 모드에서는 락온 중 휠 업이 이전 대상, 휠 다운이 다음 대상을 선택합니다.")},
			{TEXT("GamepadSensitivity"), LOCTEXT("GamepadSensitivityDesc", "게임패드 스틱으로 카메라를 돌릴 때의 감도를 조절합니다.")},
			{TEXT("GamepadDeadZone"), LOCTEXT("GamepadDeadZoneDesc", "스틱 입력을 무시하는 중앙 범위입니다. 손을 떼도 캐릭터나 카메라가 움직이면 값을 높이세요.")},
			{TEXT("VibrationEnabled"), LOCTEXT("VibrationEnabledDesc", "게임패드 진동을 켜거나 끕니다.")},
			{TEXT("VibrationIntensity"), LOCTEXT("VibrationIntensityDesc", "게임패드 진동 세기를 조절합니다.")}};
		const FText* Found = Descriptions.Find(Item);
		return Found ? *Found : FText();
	}
}

UTerSettingsWidget::UTerSettingsWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	InputConfig = ETerUIWidgetInputMode::Menu; SetIsFocusable(true);
	// --- 인벤토리 모듈 전환은 메뉴 전용 고정 입력이다. 키 목록과 중복 검사에서 제외한다.
	HiddenKeyMappings = {TEXT("InventoryPreviousModule"), TEXT("InventoryNextModule")};
}

namespace TerKeyBindingRules
{
	// --- 미할당(현재 키 없음)도 기본 키의 장치로 분류해 같은 칸에 남긴다.
	bool BelongsToDevice(const FPlayerKeyMapping& Mapping, const bool bGamepad)
	{
		const FKey Key = Mapping.GetCurrentKey().IsValid() ? Mapping.GetCurrentKey() : Mapping.GetDefaultKey();
		return Key.IsValid() && Key.IsGamepadKey() == bGamepad;
	}

	// --- 현재 키와 기본 키가 모두 없는 슬롯은 비어 있으므로 다음 할당에 재사용한다.
	bool IsEmptySlot(const FPlayerKeyMapping& Mapping)
	{
		return !Mapping.GetCurrentKey().IsValid() && !Mapping.GetDefaultKey().IsValid();
	}
}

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
	TArray<UTerSettingsChoiceButton*> Choices
	{
		Language, GraphicsMode, WindowMode, Resolution, Monitor, AudioOutput
	};
	if (LockOnMouseSwitchMode)
	{
		Choices.Add(LockOnMouseSwitchMode);
	}
	return Choices;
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
	const bool bConfirm = TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Confirm, Key);
	const EUINavigation Direction = TerUIInput::GetDirection(*this, Key);
	const bool bAdjustSlider = Cast<UTerStepSlider>(Control) && (Direction == EUINavigation::Left || Direction == EUINavigation::Right);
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
	Bind(LockOnMouseSwitchMode, GET_MEMBER_NAME_CHECKED(ThisClass, LockOnMouseSwitchMode));
	Bind(LockOnMouseSwitchPrevious, GET_MEMBER_NAME_CHECKED(ThisClass, LockOnMouseSwitchPrevious));
	Bind(LockOnMouseSwitchNext, GET_MEMBER_NAME_CHECKED(ThisClass, LockOnMouseSwitchNext));
	if (const UTerSettingsOptionRow* Row = FindOptionRow(LockOnMouseSwitchMode))
	{
		if (!LockOnMouseSwitchPrevious)
		{
			LockOnMouseSwitchPrevious = Cast<UButton>(Row->GetWidgetFromName(GET_MEMBER_NAME_CHECKED(ThisClass, LockOnMouseSwitchPrevious)));
		}
		if (!LockOnMouseSwitchNext)
		{
			LockOnMouseSwitchNext = Cast<UButton>(Row->GetWidgetFromName(GET_MEMBER_NAME_CHECKED(ThisClass, LockOnMouseSwitchNext)));
		}
	}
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
	if (ConfirmButton) { ConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ConfirmDisplay); }
	if (RevertButton) { RevertButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RevertDisplay); }
	UTerUISkinStyle* ActionStyle = UTerUIStyleSettings::Get().ActionStyle.Get();
	for (UButton* ActionButton : {ConfirmButton.Get(), RevertButton.Get()})
	{
		if (!ActionButton) { continue; }
		// Footer and display-confirmation actions use the shared action skin (placed in the WBP; wrapped here if missing).
		UTerUIButtonSkin::Wrap(ActionButton, ActionStyle);
	}
	for (UTerSettingsChoiceButton* Choice : GetChoices())
	{
		Choice->OnSelectionChanged.RemoveAll(this); Choice->OnSelectionChanged.AddUObject(this, &ThisClass::HandleChoiceChanged);
		Choice->OnPopupRequested.RemoveAll(this);
		if (Choice != LockOnMouseSwitchMode)
		{
			Choice->OnPopupRequested.AddUObject(this, &ThisClass::OpenChoicePopup);
		}
		// --- 콤보 박스 외형은 WBP_OptionsChoiceRow의 버튼 스타일을 그대로 쓴다.
	}
	if (LockOnMouseSwitchPrevious)
	{
		LockOnMouseSwitchPrevious->OnClicked.AddUniqueDynamic(this, &ThisClass::OnLockOnMouseSwitchPrevious);
	}
	if (LockOnMouseSwitchNext)
	{
		LockOnMouseSwitchNext->OnClicked.AddUniqueDynamic(this, &ThisClass::OnLockOnMouseSwitchNext);
	}
	if (LockOnMouseSwitchMode)
	{
		LockOnMouseSwitchMode->OnClicked.AddUniqueDynamic(this, &ThisClass::OnLockOnMouseSwitchNext);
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

void UTerSettingsWidget::CycleLockOnMouseSwitchMode(int32 Step)
{
	if (!LockOnMouseSwitchMode || LockOnMouseSwitchMode->GetOptionCount() == 0)
	{
		return;
	}
	const int32 Count = LockOnMouseSwitchMode->GetOptionCount();
	const int32 Index = (LockOnMouseSwitchMode->GetSelectedIndex() + Step + Count) % Count;
	LockOnMouseSwitchMode->CommitSelection(Index);
}

void UTerSettingsWidget::OnLockOnMouseSwitchPrevious()
{
	CycleLockOnMouseSwitchMode(-1);
}

void UTerSettingsWidget::OnLockOnMouseSwitchNext()
{
	CycleLockOnMouseSwitchMode(1);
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
	if (LockOnMouseSwitchMode)
	{
		LockOnMouseSwitchMode->ClearOptions();
		LockOnMouseSwitchMode->AddOption(LOCTEXT("LockOnMouseWheel", "휠 업/다운").ToString());
		LockOnMouseSwitchMode->AddOption(LOCTEXT("LockOnMouseMove", "마우스 이동").ToString());
		const int32 SelectedIndex = Settings->GetLockOnMouseSwitchMode() == ETerLockOnMouseSwitchMode::MouseMove ? 1 : 0;
		LockOnMouseSwitchMode->SetSelectedIndex(SelectedIndex);
	}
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
	if (!KeyBindingsList) { return; }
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
	// --- 행은 매번 정렬 순서대로 다시 만든다. 엔트리 위젯은 DynamicEntryBox 풀에서 재사용된다.
	KeyBindingsList->Reset();
	KeyBindingRowWidgets.Reset();
	if (!Profile)
	{
		StatusText->SetText(LOCTEXT("NoMappings", "플레이어 입력 매핑을 불러오는 중입니다."));
		return;
	}

	struct FBindingRowView
	{
		FName MappingName;
		FText DisplayName;
		FText Category;
	};
	TArray<FBindingRowView> Rows;
	for (const TPair<FName, FKeyMappingRow>& Pair : Profile->GetPlayerMappingRows())
	{
		// Saved profiles can keep rows from mappings no current IMC defines; they cannot be used, so they are hidden.
		if (!UserSettings->FindInputActionForMapping(Pair.Key) || HiddenKeyMappings.Contains(Pair.Key)) { continue; }
		// --- 현재 입력 장치의 매핑(미할당 포함)이 있는 동작만 목록에 올린다.
		for (const FPlayerKeyMapping& Mapping : Pair.Value.Mappings)
		{
			if (TerKeyBindingRules::BelongsToDevice(Mapping, bGamepad))
			{
				Rows.Add({Pair.Key, Mapping.GetDisplayName(), Mapping.GetDisplayCategory()});
				break;
			}
		}
	}
	Rows.Sort([](const FBindingRowView& A, const FBindingRowView& B)
	{
		const int32 CategoryOrder = A.Category.ToString().Compare(B.Category.ToString());
		return CategoryOrder == 0 ? A.DisplayName.ToString() < B.DisplayName.ToString() : CategoryOrder < 0;
	});

	// --- 행 외형은 KeyBindingsList의 Entry Widget Class(WBP_OptionsKeyBindingsRow)가 소유한다. 키·경고 표시는 RefreshKeyBindingRows가 채운다.
	for (const FBindingRowView& View : Rows)
	{
		UTerSettingsKeyBindingRow* Row = KeyBindingsList->CreateEntry<UTerSettingsKeyBindingRow>();
		if (!Row)
		{
			UE_LOG(LogTemp, Warning, TEXT("TerSettingsWidget: KeyBindingsList entry class must be a TerSettingsKeyBindingRow."));
			break;
		}
		FTerKeyBindingRowWidgets CachedRow;
		CachedRow.DisplayName = View.DisplayName.IsEmpty() ? FText::FromName(View.MappingName) : View.DisplayName;
		CachedRow.Row = Row;
		TArray<TWeakObjectPtr<UWidget>> RowButtons;
		for (int32 Column = 0; Column < UTerSettingsKeyBindingRow::SlotCount; ++Column)
		{
			UTerSettingsKeyBindButton* Button = Row->GetKeyButton(Column);
			Button->OnRebindRequested.AddUniqueDynamic(this, &ThisClass::OnRebindRequested);
			CachedRow.Buttons.Add(Button);
			ScrollFocusWidgets.Add(Button);
			RowButtons.Add(Button);
		}
		KeyBindingRows.Add(MoveTemp(RowButtons));
		KeyBindingRowWidgets.Add(View.MappingName, MoveTemp(CachedRow));
	}
	RefreshKeyBindingRows(NAME_None);
}

bool UTerSettingsWidget::RefreshKeyBindingRows(const FName MappingName, const FName AdditionalMappingName)
{
	const bool bGamepad = CurrentInputType == ECommonInputType::Gamepad;
	FString GamepadName;
	TerUIKeyIcons::GetInputType(GetOwningLocalPlayer(), &GamepadName);
	const UEnhancedInputUserSettings* UserSettings = GetInputUserSettings();
	const UEnhancedPlayerMappableKeyProfile* Profile = UserSettings ? UserSettings->GetActiveKeyProfile() : nullptr;
	if (!Profile) { return false; }
	const TMap<FName, FKeyMappingRow>& MappingRows = Profile->GetPlayerMappingRows();
	// --- 표시·중복 판정은 현재 키만 사용한다. 미할당 칸에 기본 키를 대신 보여 주지 않는다.
	TMap<FKey, int32> KeyUsage;
	for (const TPair<FName, FKeyMappingRow>& Row : MappingRows)
	{
		if (HiddenKeyMappings.Contains(Row.Key)) { continue; }
		for (const FPlayerKeyMapping& Mapping : Row.Value.Mappings)
		{
			const FKey Key = Mapping.GetCurrentKey();
			if (Key.IsValid() && Key.IsGamepadKey() == bGamepad) { KeyUsage.FindOrAdd(Key)++; }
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
			if (TerKeyBindingRules::BelongsToDevice(Mapping, bGamepad)) { Mappings.Add(&Mapping); }
		}
		Mappings.Sort([](const FPlayerKeyMapping& A, const FPlayerKeyMapping& B)
		{
			return static_cast<int32>(A.GetSlot()) < static_cast<int32>(B.GetSlot());
		});
		TSet<int32> UsedSlots;
		for (const FPlayerKeyMapping& Mapping : MappingRow->Mappings)
		{
			if (!TerKeyBindingRules::IsEmptySlot(Mapping)) { UsedSlots.Add(static_cast<int32>(Mapping.GetSlot())); }
		}
		bool bWarning = Mappings.IsEmpty() || !Mappings[0]->GetCurrentKey().IsValid();
		for (const FPlayerKeyMapping* Mapping : Mappings)
		{
			if (const int32* Count = KeyUsage.Find(Mapping->GetCurrentKey()); Count && *Count > 1) { bWarning = true; }
		}
		UTerSettingsKeyBindingRow* Row = Widgets->Row.Get();
		if (!Row) { return false; }
		Row->SetActionLabel(FText::Format(LOCTEXT("BindingRowLabel", "{0}{1}"),
			bWarning ? FText::FromString(TEXT("!  ")) : FText(), Widgets->DisplayName), bWarning);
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
			Button->CurrentKey = Matching ? Matching->GetCurrentKey() : FKey();
			Row->SetKey(ButtonIndex, Button->CurrentKey, GamepadName);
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
	ControlsDeviceTitle->SetText(bGamepad ? LOCTEXT("GamepadMode", "게임패드") : LOCTEXT("KeyboardMode", "키보드 & 마우스"));
	const ESlateVisibility GamepadOnly = bGamepad ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	const ESlateVisibility KeyboardOnly = bGamepad ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible;
	// --- 키 목록은 두 입력 장치가 함께 쓰고, 행은 현재 장치의 키 아이콘을 표시한다. 컨트롤러 그림은 쓰지 않는다.
	ControllerDiagram->SetVisibility(ESlateVisibility::Collapsed);
	if (UWidget* DiagramBounds = ControllerDiagram->GetParent()) { DiagramBounds->SetVisibility(ESlateVisibility::Collapsed); }
	KeyBindingsHeader->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	KeyBindingsList->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	const auto SetOptionVisibility = [this](UWidget* Control, const ESlateVisibility RowVisibility)
	{
		UWidget* Bounds = FindOptionWidget(FName(*(GetOptionName(Control).ToString() + TEXT("Bounds"))));
		if (Bounds) { Bounds->SetVisibility(RowVisibility); }
	};
	SetOptionVisibility(MouseSensitivity, KeyboardOnly);
	if (UTerSettingsOptionRow* Row = FindOptionRow(LockOnMouseSwitchMode))
	{
		Row->SetVisibility(KeyboardOnly);
	}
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
		UpdateBindingDescription(Binding->ActionLabel, Binding->MappingName);
		return;
	}
	ShowDescription(GetOptionLabel(Item), Item ? ItemDescription(GetOptionName(Item)) : FText());
}

void UTerSettingsWidget::UpdateBindingDescription(const FText& ActionLabel, const FName MappingName)
{
	const FText Title = ActionLabel.IsEmpty() ? LOCTEXT("BindingDetails", "키 설정") : ActionLabel;
	FText Description = CurrentInputType == ECommonInputType::Gamepad
		? LOCTEXT("GamepadBindingDescription", "선택하면 입력 대기 상태가 됩니다. 새 버튼을 누르면 즉시 저장되며, 다른 동작이 쓰던 버튼이면 그 동작의 입력은 미할당으로 바뀝니다.")
		: LOCTEXT("GenericBindingDescription", "선택하면 입력 대기 상태가 됩니다. 새 키를 누르면 즉시 저장되며, 다른 동작이 쓰던 키이면 그 동작의 입력은 미할당으로 바뀝니다. 미할당 항목은 노란색으로 표시됩니다.");
	// The action's own text comes from the Input Action asset (Description > Action Description).
	const UEnhancedInputUserSettings* UserSettings = MappingName.IsNone() ? nullptr : GetInputUserSettings();
	if (const UInputAction* Action = UserSettings ? UserSettings->FindInputActionForMapping(MappingName) : nullptr;
		Action && !Action->ActionDescription.IsEmpty())
	{
		Description = FText::Format(LOCTEXT("ActionBindingDescription", "{0}\n\n{1}"), Action->ActionDescription, Description);
	}
	ShowDescription(Title, Description);
}

TArray<UWidget*> UTerSettingsWidget::GetFocusWidgetsForTab(const FName Tab) const
{
    TArray<UWidget*> Items;
    const FTerSettingsFocusPage* Page = FocusPages.Find(Tab);
    if (!Page) { return Items; }
    Items.Reserve(Page->ControlNames.Num());
    for (const FName Name : Page->ControlNames)
    {
        UWidget* Control = FindOptionWidget(Name);
        if (const UTerSettingsOptionRow* Row = Cast<UTerSettingsOptionRow>(Control))
        {
            Control = Row->GetControl();
        }
        if (Control) { Items.AddUnique(Control); }
    }
    if (Page->bIncludeKeyBindings)
    {
        for (UWidget* Control : ScrollFocusWidgets)
        {
            if (Cast<UTerSettingsKeyBindButton>(Control)) { Items.AddUnique(Control); }
        }
    }
    return Items;
}

TArray<TArray<UWidget*>> UTerSettingsWidget::GetNavigationRows(const FName Tab) const
{
	TArray<TArray<UWidget*>> Rows;
	TMap<const UWidget*, int32> LayoutOrder;
	CollectLayoutOrder(GetRootWidget(), LayoutOrder);
	for (UWidget* Widget : GetFocusWidgetsForTab(Tab))
	{
		if (Cast<UTerSettingsKeyBindButton>(Widget) || !LayoutOrder.Contains(Widget) || !IsEffectivelyVisible(Widget) || !Widget->GetIsEnabled()) { continue; }
		if (Widget == LockOnMouseSwitchMode && LockOnMouseSwitchPrevious && LockOnMouseSwitchNext)
		{
			Rows.Add(
				{
					LockOnMouseSwitchPrevious, LockOnMouseSwitchMode, LockOnMouseSwitchNext
				});
			continue;
		}
		Rows.Add({Widget});
	}
	Rows.Sort([&LayoutOrder](const TArray<UWidget*>& Left, const TArray<UWidget*>& Right)
	{
		return LayoutOrder.FindChecked(Left[0]) < LayoutOrder.FindChecked(Right[0]);
	});
	if (const FTerSettingsFocusPage* Page = FocusPages.Find(Tab); Page && Page->bIncludeKeyBindings && IsEffectivelyVisible(KeyBindingsList))
	{
		const int32* ListOrder = LayoutOrder.Find(KeyBindingsList.Get());
		int32 InsertIndex = 0;
		while (ListOrder && Rows.IsValidIndex(InsertIndex) && LayoutOrder.FindChecked(Rows[InsertIndex][0]) < *ListOrder)
		{
			++InsertIndex;
		}
		if (!ListOrder) { InsertIndex = Rows.Num(); }
		for (const TArray<TWeakObjectPtr<UWidget>>& KeyRow : KeyBindingRows)
		{
			TArray<UWidget*> Row;
			for (const TWeakObjectPtr<UWidget>& Button : KeyRow) { if (Button.IsValid()) { Row.Add(Button.Get()); } }
			if (!Row.IsEmpty()) { Rows.Insert(MoveTemp(Row), InsertIndex++); }
		}
	}
	return Rows;
}

void UTerSettingsWidget::RefreshNavigation()
{
	if (Tabs.IsEmpty()) { return; }
	const TArray<TArray<UWidget*>> Rows = GetNavigationRows(CurrentTab);
	TMap<const UWidget*, int32> LayoutOrder;
	CollectLayoutOrder(GetRootWidget(), LayoutOrder);
	TArray<UButton*> LayoutTabs;
	for (int32 Index = 0; Index < Tabs.Num(); ++Index)
	{
		UButton* Button = Tabs[Index].Get();
		if (Button && LayoutOrder.Contains(Button) && IsEffectivelyVisible(CategoryTabWidgets[Index]) &&
			CategoryTabWidgets[Index]->GetIsEnabled() && Button->GetIsEnabled())
		{
			LayoutTabs.Add(Button);
		}
	}
	LayoutTabs.Sort([&LayoutOrder](const UButton& Left, const UButton& Right)
	{
		return LayoutOrder.FindChecked(&Left) < LayoutOrder.FindChecked(&Right);
	});
	for (int32 Index = 0; Index < LayoutTabs.Num(); ++Index)
	{
		UButton* Tab = LayoutTabs[Index];
		Tab->SetNavigationRuleExplicit(EUINavigation::Up, LayoutTabs[(Index + LayoutTabs.Num() - 1) % LayoutTabs.Num()]);
		Tab->SetNavigationRuleExplicit(EUINavigation::Down, LayoutTabs[(Index + 1) % LayoutTabs.Num()]);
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
	if (!Current) { for (UButton* Button : {ConfirmButton.Get(), RevertButton.Get()}) { if (Button && Button->HasUserFocus(PlayerController)) { Current = Button; break; } } }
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
	LastFocusedItem = Current;
	StyleItem(Current, true);
	StyleCategories();
	SettingsScroll->ScrollWidgetIntoView(Current, true, EDescendantScrollDestination::IntoView, 24.f);
	ShowItemDescription(Current);
}

void UTerSettingsWidget::OpenChoicePopup(UTerSettingsChoiceButton* Owner)
{
	if (!Owner || !WidgetTree || bAwaitingConfirmation || bAwaitingRebind || Owner->GetOptionCount() == 0) { return; }
	UClass* EntryClass = UTerUIStyleSettings::Get().OptionPopupEntryClass.Get();
	if (!EntryClass)
	{
		if (PopupEntryLoadHandle) { PopupEntryLoadHandle->CancelHandle(); }
		PendingPopupOwner = Owner;
		PopupEntryLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			UTerUIStyleSettings::Get().OptionPopupEntryClass.ToSoftObjectPath(),
			FStreamableDelegate::CreateUObject(this, &ThisClass::HandlePopupEntryLoaded));
		return;
	}
	PopupOwner = Owner;
	ChoicePopupList->ClearChildren();
	PopupOptions.Reset();
	ChoicePopupTitle->SetText(GetOptionLabel(Owner));

	for (int32 Index = 0; Index < Owner->GetOptionCount(); ++Index)
	{
		UUserWidget* Entry = CreateWidget<UUserWidget>(GetOwningPlayer(), EntryClass);
		UTerSettingsPopupOption* Option = Entry ? Cast<UTerSettingsPopupOption>(Entry->GetWidgetFromName(TEXT("OptionButton"))) : nullptr;
		UTerUIButtonSkin* Skin = Entry ? Cast<UTerUIButtonSkin>(Entry->GetWidgetFromName(TEXT("OptionSkin"))) : nullptr;
		if (!ensureMsgf(Option && Skin, TEXT("Option popup entry requires OptionButton and OptionSkin.")))
		{
			continue;
		}
		Option->OptionIndex = Index;
		Option->OnPicked.AddUObject(this, &ThisClass::HandlePopupOptionPicked);
		TerUIPalette::ClearButtonStyle(Option);
		Skin->SetLabelText(FText::FromString(Owner->GetOptions()[Index]));
		ChoicePopupList->AddChildToVerticalBox(Entry);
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

void UTerSettingsWidget::HandlePopupEntryLoaded()
{
    PopupEntryLoadHandle.Reset();
    UTerSettingsChoiceButton* Owner = PendingPopupOwner.Get();
    PendingPopupOwner.Reset();
    if (Owner && IsActivated() && UTerUIStyleSettings::Get().OptionPopupEntryClass.Get()) { OpenChoicePopup(Owner); }
}

void UTerSettingsWidget::CloseChoicePopup(const int32 PickedIndex)
{
    if (PopupEntryLoadHandle)
    {
        PopupEntryLoadHandle->CancelHandle();
        PopupEntryLoadHandle.Reset();
    }
    PendingPopupOwner.Reset();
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
			if (LockOnMouseSwitchMode)
			{
				LockOnMouseSwitchMode->SetSelectedIndex(0);
			}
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
	if (Button) { BeginRebind(Button->MappingName, Button->MappingSlot, Button); }
}

void UTerSettingsWidget::BeginRebind(const FName MappingName, const int32 MappingSlot, UWidget* ReturnFocus)
{
	if (bAwaitingConfirmation) { return; }
	bAwaitingRebind = true;
	RebindMappingName = MappingName;
	RebindSlot = MappingSlot;
	RebindReturnFocus = ReturnFocus;
	// --- 모달이 포커스를 가져가도 입력을 기다리는 키 칸은 펼친 상태를 유지한다.
	RebindRow = ReturnFocus ? ReturnFocus->GetTypedOuter<UTerSettingsKeyBindingRow>() : nullptr;
	RebindRowSlot = INDEX_NONE;
	if (UTerSettingsKeyBindingRow* Row = RebindRow.Get())
	{
		RebindRowSlot = Row->GetKeyButton(0) == ReturnFocus ? 0 : Row->GetKeyButton(1) == ReturnFocus ? 1 : INDEX_NONE;
		Row->SetKeyHeld(RebindRowSlot, true);
	}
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
	if (UTerSettingsKeyBindingRow* Row = RebindRow.Get()) { Row->SetKeyHeld(RebindRowSlot, false); }
	RebindRow.Reset();
	RebindRowSlot = INDEX_NONE;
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
	if (LockOnMouseSwitchMode)
	{
		const ETerLockOnMouseSwitchMode SelectedSwitchMode = LockOnMouseSwitchMode->GetSelectedIndex() == 1
			? ETerLockOnMouseSwitchMode::MouseMove : ETerLockOnMouseSwitchMode::Wheel;
		Settings->SetLockOnMouseSwitchMode(SelectedSwitchMode);
	}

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
		if (APlayerController* Player = GetOwningPlayer())
		{
			if (UWidget* Target = NativeGetDesiredFocusTarget()) { Target->SetUserFocus(Player); }
		}
		return;
	}
	if (!bPIE) { Settings->ConfirmVideoMode(); }
	Settings->SaveSettings();
	StatusText->SetText(bPIE && bDisplayChanged ? LOCTEXT("PIEDisplay", "저장했습니다. 해상도·창 모드·모니터는 독립 실행 게임에서 적용됩니다.") : FText());
}

void UTerSettingsWidget::ShowConfirmation(bool bVisible)
{
	bAwaitingConfirmation = bVisible;
	for (UButton* Button : {ConfirmButton.Get(), RevertButton.Get()})
	{
		if (!Button) { continue; }
		Button->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (UPanelWidget* Bounds = Button->GetParent())
		{
			Bounds->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		}
	}
	if (!ConfirmButton)
	{
		ConfirmHint->SetLabel(bVisible ? LOCTEXT("KeepDisplayHint", "화면 설정 유지") : LOCTEXT("ConfirmHint", "결정"));
	}
	if (!RevertButton)
	{
		BackHint->SetLabel(bVisible ? LOCTEXT("RevertDisplayHint", "되돌리기") : LOCTEXT("BackHint", "뒤로"));
	}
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
	if (ConfirmButton) { ConfirmButton->OnClicked.RemoveDynamic(this, &ThisClass::ConfirmDisplay); }
	if (RevertButton) { RevertButton->OnClicked.RemoveDynamic(this, &ThisClass::RevertDisplay); }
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
	bFocusRefreshPending = true;
	Super::NativeDestruct();
}
void UTerSettingsWidget::NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath, const FWidgetPath& NewWidgetPath, const FFocusEvent& Event)
{
	Super::NativeOnFocusChanging(PreviousFocusPath, NewWidgetPath, Event);
	// --- 포커스 변경은 Slate 적용 전이므로 다음 프레임에 한 번만 실제 대상을 읽는다.
	bFocusRefreshPending = true;
}

void UTerSettingsWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (bOptionWidgetsBound && bFocusRefreshPending)
	{
		bFocusRefreshPending = false;
		TrackFocus();
	}
	// --- 오른쪽 스틱은 포커스 위치와 관계없이 설정 페이지를 스크롤한다. 입력 대기·선택 팝업 중에는 멈춘다.
	if (StickScrollInput != 0.f && SettingsScroll && !bAwaitingRebind && !IsChoicePopupOpen())
	{
		const float Offset = SettingsScroll->GetScrollOffset() - StickScrollInput * StickScrollSpeed * InDeltaTime;
		SettingsScroll->SetScrollOffset(FMath::Clamp(Offset, 0.f, SettingsScroll->GetScrollOffsetOfEnd()));
	}
}

FReply UTerSettingsWidget::NativeOnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event)
{
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Scroll, Event.GetKey()))
	{
		const float Value = Event.GetAnalogValue();
		StickScrollInput = FMath::Abs(Value) > 0.2f ? Value : 0.f;
		return FReply::Handled();
	}
	return Super::NativeOnAnalogValueChanged(Geometry, Event);
}
UWidget* UTerSettingsWidget::NativeGetDesiredFocusTarget() const
{
	if (IsChoicePopupOpen() && !PopupOptions.IsEmpty())
	{
		// --- CommonUI는 마우스 입력 때도 포커스를 다시 잡는다. 누르거나 포커스된 항목을 돌려줘야 클릭이 취소되지 않는다.
		APlayerController* PlayerController = GetOwningPlayer();
		for (UTerSettingsPopupOption* Option : PopupOptions)
		{
			if (Option->IsPressed() || (PlayerController && Option->HasUserFocus(PlayerController))) { return Option; }
		}
		for (UTerSettingsPopupOption* Option : PopupOptions)
		{
			if (PopupOwner && Option->OptionIndex == PopupOwner->GetSelectedIndex()) { return Option; }
		}
		return PopupOptions[0];
	}
	if (bAwaitingConfirmation) { return ConfirmButton ? ConfirmButton.Get() : ConfirmHint->GetKeyHintButton(); }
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
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Back, NewKey)) { CancelRebind(); return true; }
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
	// --- 같은 장치에서 새 키를 이미 쓰던 칸을 찾는다. 메뉴 전용 고정 입력(HiddenKeyMappings)은 따로 동작하므로 제외한다.
	const FPlayerKeyMapping* Conflict = nullptr;
	for (const TPair<FName, FKeyMappingRow>& Row : Profile->GetPlayerMappingRows())
	{
		if (HiddenKeyMappings.Contains(Row.Key)) { continue; }
		for (const FPlayerKeyMapping& Mapping : Row.Value.Mappings)
		{
			const bool bOwnSlot = Mapping.GetMappingName() == RebindMappingName && static_cast<int32>(Mapping.GetSlot()) == RebindSlot;
			const FKey ExistingKey = Mapping.GetCurrentKey();
			if (!bOwnSlot && ExistingKey.IsValid() && ExistingKey.IsGamepadKey() == bGamepad && ExistingKey == NewKey)
			{
				Conflict = &Mapping;
				break;
			}
		}
		if (Conflict) { break; }
	}
	const FText ConflictName = Conflict ? Conflict->GetDisplayName() : FText();
	const FName ConflictMappingName = Conflict ? Conflict->GetMappingName() : NAME_None;
	FGameplayTagContainer FailureReason;
	if (Conflict)
	{
		// --- 중복이면 기존에 쓰던 칸을 미할당으로 바꾼다. UnMapPlayerKey는 기본 키로 되돌리므로 빈 키를 직접 할당한다.
		FMapPlayerKeyArgs ClearArgs; ClearArgs.MappingName = Conflict->GetMappingName(); ClearArgs.Slot = Conflict->GetSlot();
		ClearArgs.NewKey = EKeys::Invalid;
		UserSettings->MapPlayerKey(ClearArgs, FailureReason);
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
	UWidget* FocusTarget = RebindReturnFocus.Get();
	for (UWidget* Widget : ScrollFocusWidgets)
	{
		if (UTerSettingsKeyBindButton* Binding = Cast<UTerSettingsKeyBindButton>(Widget);
			Binding && Binding->MappingName == Args.MappingName && Binding->MappingSlot == static_cast<int32>(Args.Slot))
		{ FocusTarget = Binding; break; }
	}
	if (FocusTarget && GetOwningPlayer()) { FocusTarget->SetUserFocus(GetOwningPlayer()); }
	FocusedWidget.Reset();
	StatusText->SetText(Conflict ? FText::Format(LOCTEXT("RebindCleared", "{0} 동작의 기존 입력을 미할당으로 바꾸고 저장했습니다."), ConflictName)
		: LOCTEXT("RebindSaved", "키 설정을 변경하고 저장했습니다."));
	return FReply::Handled();
}
FReply UTerSettingsWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	// --- 뒤로 키가 먼저다. 뒤로 키가 아닌 메뉴 키(Start)만 일시정지 메뉴 전체를 닫는다.
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Back, Key)) { if (!Event.IsRepeat()) { HandleBackStep(); } return FReply::Handled(); }
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Menu, Key))
	{
		if (ATerPlayerController* PlayerController = Cast<ATerPlayerController>(GetOwningPlayer()); PlayerController && PlayerController->IsPauseMenuOpen())
		{
			PlayerController->ClosePauseMenu();
			return FReply::Handled();
		}
	}
	if (!IsChoicePopupOpen() && !Event.IsRepeat())
	{
		if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Option_ResetAll, Key)) { RequestReset(true); return FReply::Handled(); }
		if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Option_Reset, Key)) { RequestReset(false); return FReply::Handled(); }
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}
FReply UTerSettingsWidget::NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event)
{
	return HandleRebindKeyUp(Event) ? FReply::Handled() : Super::NativeOnKeyUp(Geometry, Event);
}

UTerMainMenuWidget::UTerMainMenuWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{ InputConfig = ETerUIWidgetInputMode::Menu; SetIsFocusable(true); }

void UTerMainMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	UPanelWidget* Layout = StartButton ? StartButton->GetParent() : nullptr;
	APlayerController* PlayerController = GetOwningPlayer();
	if (!Layout || !PlayerController)
	{
		return;
	}

	MeridianTrainingButton = CreateWidget<UTerMenuTabWidget>(PlayerController, StartButton->GetClass());
	if (!MeridianTrainingButton)
	{
		return;
	}

	MeridianTrainingButton->SetLabel(LOCTEXT("MeridianTraining", "메리디언 훈련"));
	MeridianTrainingButton->LabelJustification = StartButton->LabelJustification;
	MeridianTrainingButton->SetVisibility(ESlateVisibility::Collapsed);

	const int32 ContinueIndex = Layout->GetChildIndex(ContinueButton);
	const int32 PreviousIndex = FMath::Max(Layout->GetChildIndex(StartButton), ContinueIndex);
	Layout->InsertChildAt(PreviousIndex + 1, MeridianTrainingButton, StartButton->Slot);
	MeridianTrainingButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenMeridianTraining);
}

void UTerMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	StartButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::StartGame);
	SettingsButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenSettings);
	ExitButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::ExitGame);

	bContinueAvailable = false;
	bLevelTravelRequested = false;
	if (MeridianTrainingButton)
	{
		MeridianTrainingButton->SetVisibility(IsMeridianTrainingAvailable()
			? ESlateVisibility::Visible
			: ESlateVisibility::Collapsed);
		MeridianTrainingButton->SetTabEnabled(true);
	}

	if (ContinueButton && ContinueButton->GetButton())
	{
		const UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
		bContinueAvailable = Save && Save->HasAutoSave();
		ContinueButton->SetVisibility(bContinueAvailable ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		ContinueButton->SetIsEnabled(false);
		ContinueButton->GetButton()->OnClicked.AddUniqueDynamic(this, &ThisClass::ContinueGame);
		if (bContinueAvailable)
		{
			if (UTerRestCatalogSubsystem* Catalog = GetGameInstance()->GetSubsystem<UTerRestCatalogSubsystem>())
			{
				Catalog->CallOrRegister_OnCatalogReady(
					FSimpleMulticastDelegate::FDelegate::CreateUObject(this, &ThisClass::HandleCatalogReady));
			}
		}
	}
	RefreshMenuNavigation();
	ShowPendingLoadFailure();
}

void UTerMainMenuWidget::HandleCatalogReady()
{
	if (!bContinueAvailable || bLevelTravelRequested || !ContinueButton || !ContinueButton->GetButton())
	{
		return;
	}
	ContinueButton->SetIsEnabled(true);
	RefreshMenuNavigation();
}

void UTerMainMenuWidget::RefreshMenuNavigation()
{
	const UPanelWidget* Layout = StartButton->GetParent();
	if (!Layout)
	{
		return;
	}

	TArray<UButton*, TInlineAllocator<5>> Buttons;
	for (int32 Index = 0; Index < Layout->GetChildrenCount(); ++Index)
	{
		UWidget* Entry = Layout->GetChildAt(Index);
		if (Entry != StartButton.Get() && Entry != ContinueButton.Get() && Entry != MeridianTrainingButton.Get()
			&& Entry != SettingsButton.Get() && Entry != ExitButton.Get())
		{
			continue;
		}

		const UTerMenuTabWidget* Tab = Cast<UTerMenuTabWidget>(Entry);
		if (UButton* Button = Tab ? Tab->GetButton() : nullptr;
			Button && IsEffectivelyVisible(Entry) && Entry->GetIsEnabled() && Button->GetIsEnabled())
		{
			Buttons.Add(Button);
		}
	}
	for (int32 Index = 0; Index < Buttons.Num(); ++Index)
	{
		Buttons[Index]->SetNavigationRuleExplicit(EUINavigation::Up, Buttons[(Index + Buttons.Num() - 1) % Buttons.Num()]);
		Buttons[Index]->SetNavigationRuleExplicit(EUINavigation::Down, Buttons[(Index + 1) % Buttons.Num()]);
	}
}

void UTerMainMenuWidget::ShowPendingLoadFailure()
{
	if (!IsActivated())
	{
		return;
	}
	UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
	FTerSaveOperationCompletedMessage Failure;
	if (!Save || !Save->GetLastPendingLoadFailure(Failure))
	{
		return;
	}

	const FText FailureText = LOCTEXT("ContinueLoadFailed", "자동 저장 데이터를 불러오지 못했습니다.");
	MenuStatus->SetText(FailureText);
	UTerUIManagerSubsystem* Manager = GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>();
	if (!Manager || !Manager->IsPolicyInitialized() || !ConfirmDialogClass)
	{
		return;
	}
	UTerConfirmDialogWidget* Dialog = Cast<UTerConfirmDialogWidget>(Manager->PushWidgetForPlayer(
		GetOwningLocalPlayer(), UITags::UI_Layer_Modal, ConfirmDialogClass));
	if (!Dialog)
	{
		return;
	}
	FTerUIDialogDescriptor Descriptor;
	Descriptor.Header = LOCTEXT("ContinueLoadFailedHeader", "불러오기 실패");
	Descriptor.Body = FailureText;
	Descriptor.ConfirmText = LOCTEXT("ContinueLoadFailedConfirm", "확인");
	Descriptor.CancelText = LOCTEXT("ContinueLoadFailedClose", "닫기");
	Dialog->SetupDialog(Descriptor);
	Save->ClearLastPendingLoadFailure();
}

void UTerMainMenuWidget::NativeOnActivated()
{
	Super::NativeOnActivated();
	// --- 메뉴 진입 시 시작 버튼을 선택해 첫 방향 입력부터 탐색할 수 있게 한다.
	if (StartButton && StartButton->GetButton() && GetOwningPlayer())
	{
		StartButton->GetButton()->SetUserFocus(GetOwningPlayer());
	}
	ShowPendingLoadFailure();
}

FReply UTerMainMenuWidget::NativeOnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event)
{
	// --- 배경이나 CommonUI가 메뉴 자체에 준 포커스를 실제 조작 버튼으로 전달한다.
	if (UWidget* Target = NativeGetDesiredFocusTarget(); Target && GetOwningPlayer())
	{
		Target->SetUserFocus(GetOwningPlayer());
		return FReply::Handled();
	}
	return Super::NativeOnFocusReceived(Geometry, Event);
}

UWidget* UTerMainMenuWidget::NativeGetDesiredFocusTarget() const
{
	// Keep the focused entry when CommonUI refocuses on an input method change (see UTerPauseMenuWidget).
	if (APlayerController* PlayerController = GetOwningPlayer())
	{
		UButton* Continue = ContinueButton ? ContinueButton->GetButton() : nullptr;
		UButton* Training = MeridianTrainingButton ? MeridianTrainingButton->GetButton() : nullptr;
		for (UButton* Button :
		{
			Continue, Training, StartButton->GetButton(), SettingsButton->GetButton(), ExitButton->GetButton()
		}
		)
		{
			if (Button && IsEffectivelyVisible(Button) && Button->GetIsEnabled() && Button->HasUserFocus(PlayerController))
			{
				return Button;
			}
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
	bContinueAvailable = false;
	if (ContinueButton && ContinueButton->GetButton())
	{
		ContinueButton->GetButton()->OnClicked.RemoveDynamic(this, &ThisClass::ContinueGame);
	}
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
	if (bLevelTravelRequested)
	{
		return;
	}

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
	bLevelTravelRequested = true;
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TSoftObjectPtr<UWorld>(Map), true, Options);
}

void UTerMainMenuWidget::ContinueGame()
{
	if (!bContinueAvailable || bLevelTravelRequested)
	{
		return;
	}
	if (!StartExperience)
	{
		MenuStatus->SetText(LOCTEXT("NoExperience", "시작 Experience가 설정되지 않았습니다."));
		return;
	}
	UGameInstance* GameInstance = GetGameInstance();
	UTerSaveGameSubsystem* Save = GameInstance->GetSubsystem<UTerSaveGameSubsystem>();
	const UTerGlobalWorldProgressSubsystem* Progress = GameInstance->GetSubsystem<UTerGlobalWorldProgressSubsystem>();
	const UTerRestCatalogSubsystem* Catalog = GameInstance->GetSubsystem<UTerRestCatalogSubsystem>();
	if (!Save || !Catalog || !Catalog->IsCatalogReady())
	{
		return;
	}
	if (Save->IsSaveInProgress() || Save->IsRuntimeLoadPending())
	{
		MenuStatus->SetText(LOCTEXT("ContinueBusy", "저장·불러오기 중에는 이어하기를 시작할 수 없습니다."));
		return;
	}

	const FString& SlotName = UTerSaveGameSubsystem::GetAutoSaveSlotName();
	if (!Save->RequestLoadForNextRuntime(SlotName))
	{
		MenuStatus->SetText(LOCTEXT("ContinueQueueFailed", "자동 저장 데이터를 불러올 준비를 하지 못했습니다."));
		return;
	}

	FSoftObjectPath Map;
	FTerWorldProgressRestPoint LastRest;
	FString CurrentMap;
	if (Progress && Progress->ReadCurrentMapFromSlot(SlotName, CurrentMap))
	{
		// A level transition saved after leaving the rest point's map; resume on its destination.
		Map = FSoftObjectPath(FTopLevelAssetPath(FName(CurrentMap), FName(FPackageName::GetShortName(CurrentMap))));
	}
	else if (Progress && Progress->ReadLastRestFromSlot(SlotName, LastRest))
	{
		if (const FTerRestCatalogEntry* Entry = Catalog->FindRest(LastRest.Id))
		{
			Map = Entry->Map.ToSoftObjectPath();
		}
	}
	if (Map.IsNull())
	{
		Map = UAssetManager::Get().GetPrimaryAssetPath(StartExperience->MapID);
		if (Map.IsNull() && StartExperience->MapID.PrimaryAssetName.ToString().StartsWith(TEXT("/Game/")))
		{
			Map = FSoftObjectPath(StartExperience->MapID.PrimaryAssetName.ToString());
		}
	}
	if (Map.IsNull())
	{
		Save->ClearPendingLoadForNextRuntime();
		MenuStatus->SetText(LOCTEXT("NoMap", "시작 Experience의 맵을 찾지 못했습니다."));
		return;
	}

	FString Options = TEXT("Experience=") + StartExperience->ExperienceID.PrimaryAssetName.ToString();
	for (const auto& Pair : StartExperience->ExtraArgs)
	{
		Options += TEXT("?") + Pair.Key + TEXT("=") + Pair.Value;
	}
	bLevelTravelRequested = true;
	ContinueButton->SetIsEnabled(false);
	StartButton->SetIsEnabled(false);
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TSoftObjectPtr<UWorld>(Map), true, Options);
}

bool UTerMainMenuWidget::IsMeridianTrainingAvailable() const
{
	if (GetWorld() && GetWorld()->IsPlayInEditor())
	{
		return true;
	}

	UGameInstance* GameInstance = GetGameInstance();
	const UTerSaveGameSubsystem* Save = GameInstance ? GameInstance->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	UTerGlobalWorldProgressSubsystem* Progress = GameInstance ? GameInstance->GetSubsystem<UTerGlobalWorldProgressSubsystem>() : nullptr;
	FString Json;
	int32 Version = 0;
	if (!Save || !Progress || !Save->ReadSlotSection(UTerSaveGameSubsystem::GetAutoSaveSlotName(),
		Progress->GetSaveCategory(), Progress->GetSaveSectionName(), Json, Version))
	{
		return false;
	}

	FString Error;
	const int32 CurrentVersion = Progress->GetSaveSectionVersion();
	for (; Version < CurrentVersion; ++Version)
	{
		if (!Progress->MigrateSaveData(Version, Json, Error))
		{
			return false;
		}
	}

	FTerGlobalWorldProgressSaveData Data;
	if (Version != CurrentVersion
		|| !FTerSaveSectionSerialization::JsonToStruct(Json, FTerGlobalWorldProgressSaveData::StaticStruct(), &Data, Error))
	{
		return false;
	}

	const FTerWorldProgressMapSaveData* MapData = Data.Maps.Find(TEXT("/Game/Ter/Map/M2_UnderGround/L_M2_Underground_P"));
	// PersistentId of the story map's Boss_Crunch spawner.
	const FTerWorldProgressKey CrunchDefeated
	{
		TerWorldProgressTags::Kind_Defeated,
		FGuid(0xD544F708, 0xDEAEBB16, 0x6DB5B34E, 0x6AB753B5)
	};
	return MapData && MapData->Completed.Contains(CrunchDefeated);
}

void UTerMainMenuWidget::OpenMeridianTraining()
{
	const UWorld* World = GetWorld();
	if (!World || bLevelTravelRequested || !MeridianTrainingButton || !IsEffectivelyVisible(MeridianTrainingButton))
	{
		return;
	}

	if (World->IsPlayInEditor())
	{
		UTerGlobalWorldProgressSubsystem* Progress = GetGameInstance()->GetSubsystem<UTerGlobalWorldProgressSubsystem>();
		if (!Progress || !Progress->StartNewGame())
		{
			MenuStatus->SetText(LOCTEXT("MeridianTrainingBusy", "저장·불러오기 중에는 메리디언 훈련을 시작할 수 없습니다."));
			return;
		}
	}
	else
	{
		// The training map uses the main Experience, so carry the campaign snapshot into its save runtime.
		UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
		if (!Save || Save->IsSaveInProgress() || Save->IsRuntimeLoadPending()
			|| !Save->RequestLoadForNextRuntime(UTerSaveGameSubsystem::GetAutoSaveSlotName()))
		{
			MenuStatus->SetText(LOCTEXT("MeridianTrainingLoadFailed", "메리디언 훈련에 사용할 자동 저장 데이터를 불러올 준비를 하지 못했습니다."));
			return;
		}
	}

	bLevelTravelRequested = true;
	MeridianTrainingButton->SetTabEnabled(false);
	const TSoftObjectPtr<UWorld> TrainingMap(
		FSoftObjectPath(TEXT("/Game/Ter/Map/Training/Variants/L_Training_Meridian.L_Training_Meridian")));
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TrainingMap);
}

void UTerMainMenuWidget::ExitGame()
{ UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false); }

#undef LOCTEXT_NAMESPACE
