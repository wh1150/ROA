#include "UI/FrontEnd/TerKeyHintWidget.h"

#include "Blueprint/WidgetTree.h"
#include "CommonInputSubsystem.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "CommonTextBlock.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerKeyHintWidget)

namespace TerUIKeyIcons
{
	namespace TerKeyHintWidgetPrivate
	{
		const TCHAR* IconRoot = TEXT("/Game/Ter/UI/Foundation/Texture/Controller_Icon");

		FSoftObjectPath MakePath(const TCHAR* Folder, const TCHAR* Name)
		{
			return FSoftObjectPath(FString::Printf(TEXT("%s/%s/Default/%s.%s"), IconRoot, Folder, Name, Name));
		}
	}
	using namespace TerKeyHintWidgetPrivate;

	bool IsPlayStationGamepad(const FString& GamepadName)
	{
		return GamepadName.Contains(TEXT("PlayStation"), ESearchCase::IgnoreCase) || GamepadName.StartsWith(TEXT("PS"), ESearchCase::IgnoreCase);
	}

	bool IsNintendoGamepad(const FString& GamepadName)
	{
		return GamepadName.Contains(TEXT("Nintendo"), ESearchCase::IgnoreCase) || GamepadName.Contains(TEXT("Switch"), ESearchCase::IgnoreCase);
	}

	FSoftObjectPath ResolveIconPath(const ETerUIKeyHint Hint, const ECommonInputType InputType, const FString& GamepadName)
	{
		if (InputType != ECommonInputType::Gamepad)
		{
			switch (Hint)
			{
			case ETerUIKeyHint::Back: return MakePath(TEXT("Keyboard___Mouse"), TEXT("keyboard_escape"));
			case ETerUIKeyHint::Confirm: return MakePath(TEXT("Keyboard___Mouse"), TEXT("keyboard_enter"));
			case ETerUIKeyHint::Reset: return MakePath(TEXT("Keyboard___Mouse"), TEXT("keyboard_r"));
			case ETerUIKeyHint::ResetAll: return MakePath(TEXT("Keyboard___Mouse"), TEXT("keyboard_backspace"));
			case ETerUIKeyHint::TabPrevious: return MakePath(TEXT("Keyboard___Mouse"), TEXT("keyboard_q"));
			case ETerUIKeyHint::TabNext: return MakePath(TEXT("Keyboard___Mouse"), TEXT("keyboard_e"));
			case ETerUIKeyHint::Respawn: return MakePath(TEXT("Keyboard___Mouse"), TEXT("keyboard_r"));
			}
		}
		if (IsPlayStationGamepad(GamepadName))
		{
			switch (Hint)
			{
			case ETerUIKeyHint::Back: return MakePath(TEXT("PlayStation_Series"), TEXT("playstation_button_circle"));
			case ETerUIKeyHint::Confirm: return MakePath(TEXT("PlayStation_Series"), TEXT("playstation_button_cross"));
			case ETerUIKeyHint::Reset: return MakePath(TEXT("PlayStation_Series"), TEXT("playstation_button_triangle"));
			case ETerUIKeyHint::ResetAll: return MakePath(TEXT("PlayStation_Series"), TEXT("playstation_button_square"));
			case ETerUIKeyHint::TabPrevious: return MakePath(TEXT("PlayStation_Series"), TEXT("playstation_trigger_l1"));
			case ETerUIKeyHint::TabNext: return MakePath(TEXT("PlayStation_Series"), TEXT("playstation_trigger_r1"));
			case ETerUIKeyHint::Respawn: return MakePath(TEXT("PlayStation_Series"), TEXT("playstation_button_cross"));
			}
		}
		if (IsNintendoGamepad(GamepadName))
		{
			// Face buttons follow the physical position Unreal reports (FaceButton_Right = A on Nintendo).
			switch (Hint)
			{
			case ETerUIKeyHint::Back: return MakePath(TEXT("Nintendo_Switch"), TEXT("switch_button_a"));
			case ETerUIKeyHint::Confirm: return MakePath(TEXT("Nintendo_Switch"), TEXT("switch_button_b"));
			case ETerUIKeyHint::Reset: return MakePath(TEXT("Nintendo_Switch"), TEXT("switch_button_x"));
			case ETerUIKeyHint::ResetAll: return MakePath(TEXT("Nintendo_Switch"), TEXT("switch_button_y"));
			case ETerUIKeyHint::TabPrevious: return MakePath(TEXT("Nintendo_Switch"), TEXT("switch_button_l"));
			case ETerUIKeyHint::TabNext: return MakePath(TEXT("Nintendo_Switch"), TEXT("switch_button_r"));
			case ETerUIKeyHint::Respawn: return MakePath(TEXT("Nintendo_Switch"), TEXT("switch_button_b"));
			}
		}
		switch (Hint)
		{
		case ETerUIKeyHint::Back: return MakePath(TEXT("Xbox_Series"), TEXT("xbox_button_b"));
		case ETerUIKeyHint::Confirm: return MakePath(TEXT("Xbox_Series"), TEXT("xbox_button_a"));
		case ETerUIKeyHint::Reset: return MakePath(TEXT("Xbox_Series"), TEXT("xbox_button_y"));
		case ETerUIKeyHint::ResetAll: return MakePath(TEXT("Xbox_Series"), TEXT("xbox_button_x"));
		case ETerUIKeyHint::TabPrevious: return MakePath(TEXT("Xbox_Series"), TEXT("xbox_lb"));
		case ETerUIKeyHint::TabNext: return MakePath(TEXT("Xbox_Series"), TEXT("xbox_rb"));
		case ETerUIKeyHint::Respawn: return MakePath(TEXT("Xbox_Series"), TEXT("xbox_button_a"));
		}
		return FSoftObjectPath();
	}

	void GetPreloadPaths(TArray<FSoftObjectPath>& OutPaths)
	{
		static constexpr ETerUIKeyHint Hints[] =
		{
			ETerUIKeyHint::Back,
			ETerUIKeyHint::Confirm,
			ETerUIKeyHint::Reset,
			ETerUIKeyHint::ResetAll,
			ETerUIKeyHint::TabPrevious,
			ETerUIKeyHint::TabNext,
			ETerUIKeyHint::Respawn
		};
		for (const ETerUIKeyHint Hint : Hints)
		{
			OutPaths.AddUnique(ResolveIconPath(Hint, ECommonInputType::MouseAndKeyboard, FString()));
			OutPaths.AddUnique(ResolveIconPath(Hint, ECommonInputType::Gamepad, FString()));
			OutPaths.AddUnique(ResolveIconPath(Hint, ECommonInputType::Gamepad, TEXT("PS5")));
			OutPaths.AddUnique(ResolveIconPath(Hint, ECommonInputType::Gamepad, TEXT("Nintendo Switch")));
		}
	}

	UTexture2D* FindLoadedIcon(const ETerUIKeyHint Hint, const ECommonInputType InputType, const FString& GamepadName)
	{
		return Cast<UTexture2D>(ResolveIconPath(Hint, InputType, GamepadName).ResolveObject());
	}

	ECommonInputType GetInputType(const ULocalPlayer* LocalPlayer, FString* OutGamepadName)
	{
		const UCommonInputSubsystem* CommonInput = LocalPlayer ? UCommonInputSubsystem::Get(LocalPlayer) : nullptr;
		if (!CommonInput) { return ECommonInputType::MouseAndKeyboard; }
		if (OutGamepadName) { *OutGamepadName = CommonInput->GetCurrentGamepadName().ToString(); }
		return CommonInput->GetCurrentInputType();
	}
}

UTerKeyHintWidget::UTerKeyHintWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetVisibilityInternal(ESlateVisibility::HitTestInvisible);
}

TSharedRef<SWidget> UTerKeyHintWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("KeyHintRow"));
		KeyIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("KeyIcon"));
		KeyLabel = WidgetTree->ConstructWidget<UCommonTextBlock>(UCommonTextBlock::StaticClass(), TEXT("KeyLabel"));
		UHorizontalBoxSlot* IconSlot = Row->AddChildToHorizontalBox(KeyIcon);
		IconSlot->SetVerticalAlignment(VAlign_Center);
		IconSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
		Row->AddChildToHorizontalBox(KeyLabel)->SetVerticalAlignment(VAlign_Center);
		WidgetTree->RootWidget = Row;
	}
	return Super::RebuildWidget();
}

void UTerKeyHintWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	if (KeyLabel)
	{
		if (LabelTextStyle) KeyLabel->SetStyle(LabelTextStyle);
		KeyLabel->SetText(Label);
		KeyLabel->SetVisibility(Label.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	ApplyIcon(ECommonInputType::MouseAndKeyboard, FString());
}

void UTerKeyHintWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (UCommonInputSubsystem* CommonInput = GetOwningLocalPlayer() ? UCommonInputSubsystem::Get(GetOwningLocalPlayer()) : nullptr)
	{
		CommonInput->OnInputMethodChangedNative.AddUObject(this, &ThisClass::HandleInputMethodChanged);
	}
	RefreshIcon();
}

void UTerKeyHintWidget::NativeDestruct()
{
	if (UCommonInputSubsystem* CommonInput = GetOwningLocalPlayer() ? UCommonInputSubsystem::Get(GetOwningLocalPlayer()) : nullptr)
	{
		CommonInput->OnInputMethodChangedNative.RemoveAll(this);
	}
	Super::NativeDestruct();
}

void UTerKeyHintWidget::SetLabel(const FText& InLabel)
{
	Label = InLabel;
	if (KeyLabel)
	{
		KeyLabel->SetText(Label);
		KeyLabel->SetVisibility(Label.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void UTerKeyHintWidget::SetHint(const ETerUIKeyHint InHint)
{
	Hint = InHint;
	RefreshIcon();
}

void UTerKeyHintWidget::RefreshIcon()
{
	FString GamepadName;
	const ECommonInputType InputType = TerUIKeyIcons::GetInputType(GetOwningLocalPlayer(), &GamepadName);
	ApplyIcon(InputType, GamepadName);
}

void UTerKeyHintWidget::HandleInputMethodChanged(ECommonInputType)
{
	RefreshIcon();
}

void UTerKeyHintWidget::ApplyIcon(const ECommonInputType InputType, const FString& GamepadName)
{
	if (!KeyIcon) { return; }
	KeyIcon->SetBrushFromTexture(TerUIKeyIcons::FindLoadedIcon(Hint, InputType, GamepadName), false);
	KeyIcon->SetDesiredSizeOverride(IconSize);
}
