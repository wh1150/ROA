#include "UI/FrontEnd/TerKeyHintWidget.h"

#include "CommonInputSubsystem.h"
#include "Components/Image.h"
#include "Components/Button.h"
#include "CommonTextBlock.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Framework/Application/SlateApplication.h"
#include "UserSettings/EnhancedInputUserSettings.h"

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

		bool IsDirectionHint(ETerUIKeyHint Hint)
		{
			return Hint >= ETerUIKeyHint::DirectionVertical && Hint <= ETerUIKeyHint::DirectionRight;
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
		if (IsDirectionHint(Hint))
		{
			for (const FTerDirectionHintIcons& Icons : GetDefault<UTerKeyHintWidget>()->DirectionIcons)
			{
				if (Icons.Hint != Hint)
				{
					continue;
				}
				if (InputType != ECommonInputType::Gamepad)
				{
					return Icons.Keyboard.ToSoftObjectPath();
				}
				if (IsPlayStationGamepad(GamepadName) && !Icons.PlayStation.IsNull())
				{
					return Icons.PlayStation.ToSoftObjectPath();
				}
				if (IsNintendoGamepad(GamepadName) && !Icons.Nintendo.IsNull())
				{
					return Icons.Nintendo.ToSoftObjectPath();
				}
				return Icons.Xbox.ToSoftObjectPath();
			}
			return FSoftObjectPath();
		}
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
			default: break;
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
			default: break;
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
			default: break;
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
		default: break;
		}
		return FSoftObjectPath();
	}

	void GetPreloadPaths(TArray<FSoftObjectPath>& OutPaths)
	{
		// Rebound letter/number keys must also be cooked and ready in the UI client bundle.
		const FString Keys = TEXT("abcdefghijklmnopqrstuvwxyz0123456789");
		for (TCHAR Key : Keys)
		{
			const FString Name = FString::Printf(TEXT("keyboard_%c"), Key);
			OutPaths.AddUnique(MakePath(TEXT("Keyboard___Mouse"), *Name));
		}
		// Default dash key; shown by the QTE prompt through the action icon lookup.
		OutPaths.AddUnique(MakePath(TEXT("Keyboard___Mouse"), TEXT("keyboard_shift")));
		// Modifier and mouse keys shown by control hints.
		for (const TCHAR* Name : {TEXT("keyboard_ctrl"), TEXT("mouse_left"), TEXT("mouse_right"), TEXT("mouse_scroll")})
		{
			OutPaths.AddUnique(MakePath(TEXT("Keyboard___Mouse"), Name));
		}
		// 2D actions (movement, camera) show the mouse or a stick.
		OutPaths.AddUnique(MakePath(TEXT("Keyboard___Mouse"), TEXT("mouse_move")));
		const TCHAR* TriggerFolders[] = {TEXT("Xbox_Series"), TEXT("PlayStation_Series"), TEXT("Nintendo_Switch")};
		const TCHAR* Triggers[][4] = {{TEXT("xbox_lt"), TEXT("xbox_rt"), TEXT("xbox_stick_l"), TEXT("xbox_stick_r")},
			{TEXT("playstation_trigger_l2"), TEXT("playstation_trigger_r2"), TEXT("playstation_stick_l"), TEXT("playstation_stick_r")},
			{TEXT("switch_button_zl"), TEXT("switch_button_zr"), TEXT("switch_stick_l"), TEXT("switch_stick_r")}};
		for (int32 Platform = 0; Platform < 3; ++Platform)
		{
			for (const TCHAR* Trigger : Triggers[Platform])
			{
				OutPaths.AddUnique(MakePath(TriggerFolders[Platform], Trigger));
			}
		}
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
		for (const FTerDirectionHintIcons& Icons : GetDefault<UTerKeyHintWidget>()->DirectionIcons)
		{
			for (const TSoftObjectPtr<UTexture2D>* Icon : {&Icons.Keyboard, &Icons.Xbox, &Icons.PlayStation, &Icons.Nintendo})
			{
				if (!Icon->IsNull())
				{
					OutPaths.AddUnique(Icon->ToSoftObjectPath());
				}
			}
		}
	}

	void GetActionKeys(const TArray<FKey>& MappedKeys, bool bGamepad, TArray<FKey>& OutKeys)
	{
		OutKeys.Reset();
		for (const FKey& Mapped : MappedKeys)
		{
			if (!Mapped.IsValid() || Mapped.IsTouch() || Mapped.IsGamepadKey() != bGamepad)
			{
				continue;
			}
			FKey Key = Mapped;
			if (Key == EKeys::Gamepad_LeftX || Key == EKeys::Gamepad_LeftY || Key == EKeys::Gamepad_LeftStick_Up
				|| Key == EKeys::Gamepad_LeftStick_Down || Key == EKeys::Gamepad_LeftStick_Left || Key == EKeys::Gamepad_LeftStick_Right)
			{
				Key = EKeys::Gamepad_Left2D;
			}
			else if (Key == EKeys::Gamepad_RightX || Key == EKeys::Gamepad_RightY || Key == EKeys::Gamepad_RightStick_Up
				|| Key == EKeys::Gamepad_RightStick_Down || Key == EKeys::Gamepad_RightStick_Left || Key == EKeys::Gamepad_RightStick_Right)
			{
				Key = EKeys::Gamepad_Right2D;
			}
			else if (Key == EKeys::MouseX || Key == EKeys::MouseY)
			{
				Key = EKeys::Mouse2D;
			}
			OutKeys.AddUnique(Key);
		}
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
	SetVisibilityInternal(ESlateVisibility::SelfHitTestInvisible);
}

void UTerKeyHintWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	if (KeyLabel)
	{
		// --- 위젯 배치는 WBP가 소유하고 기존 인스턴스의 표시 설정만 적용한다.
		if (LabelTextStyle)
		{
			KeyLabel->SetStyle(LabelTextStyle);
		}
		if (KeyIcon)
		{
			KeyIcon->SetDesiredSizeOverride(IconSize);
		}
		KeyLabel->SetText(Label);
		KeyLabel->SetVisibility(Label.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	ApplyIcon(ECommonInputType::MouseAndKeyboard, FString());
}

void UTerKeyHintWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (KeyHintButton)
	{
		KeyHintButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleClicked);
	}
	if (ULocalPlayer* Player = GetOwningLocalPlayer())
	{
		if (auto* Input = Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			Input->ControlMappingsRebuiltDelegate.AddUniqueDynamic(this, &ThisClass::HandleMappingsRebuilt);
		}
	}
	if (UCommonInputSubsystem* CommonInput = GetOwningLocalPlayer() ? UCommonInputSubsystem::Get(GetOwningLocalPlayer()) : nullptr)
	{
		CommonInput->OnInputMethodChangedNative.AddUObject(this, &ThisClass::HandleInputMethodChanged);
	}
	RefreshIcon();
}

void UTerKeyHintWidget::NativeDestruct()
{
	if (KeyHintButton)
	{
		KeyHintButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleClicked);
	}
	ClickTarget.Reset();
	if (ULocalPlayer* Player = GetOwningLocalPlayer())
	{
		if (auto* Input = Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			Input->ControlMappingsRebuiltDelegate.RemoveDynamic(this, &ThisClass::HandleMappingsRebuilt);
		}
	}
	if (IconLoadHandle)
	{
		IconLoadHandle->CancelHandle();
		IconLoadHandle.Reset();
	}
	RequestedIcon.Reset();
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

void UTerKeyHintWidget::SetClickTarget(UButton* Button)
{
	ClickTarget = Button != KeyHintButton.Get() ? Button : nullptr;
}

void UTerKeyHintWidget::SetIconOverride(UTexture2D* Texture)
{
	if (IconOverride.Get() == Texture)
	{
		return;
	}

	IconOverride = Texture;
	if (IconLoadHandle)
	{
		IconLoadHandle->CancelHandle();
		IconLoadHandle.Reset();
	}
	RequestedIcon.Reset();
	RefreshIcon();
}

void UTerKeyHintWidget::HandleClicked()
{
	if (UButton* Target = ClickTarget.Get())
	{
		if (Target->GetIsEnabled() && Target->IsVisible())
		{
			Target->OnClicked.Broadcast();
		}
		return;
	}
	const EUINavigation Direction = ResolveClickDirection();
	if (Direction != EUINavigation::Invalid)
	{
		OnDirectionClicked.Broadcast(Direction);
	}
	OnClicked.Broadcast();
}

EUINavigation UTerKeyHintWidget::ResolveClickDirection() const
{
	switch (Hint)
	{
	case ETerUIKeyHint::DirectionUp: return EUINavigation::Up;
	case ETerUIKeyHint::DirectionDown: return EUINavigation::Down;
	case ETerUIKeyHint::DirectionLeft: return EUINavigation::Left;
	case ETerUIKeyHint::DirectionRight: return EUINavigation::Right;
	default: break;
	}

	if (!TerUIKeyIcons::IsDirectionHint(Hint) || !KeyIcon || !FSlateApplication::IsInitialized())
	{
		return EUINavigation::Invalid;
	}
	const FGeometry& Geometry = KeyIcon->GetCachedGeometry();
	const FVector2D CursorScreenPosition = FSlateApplication::Get().GetCursorPos();
	const FVector2D Size = Geometry.GetLocalSize();
	if (Size.X <= 0 || Size.Y <= 0 || !Geometry.IsUnderLocation(CursorScreenPosition))
	{
		return EUINavigation::Invalid;
	}
	const FVector2D Offset = Geometry.AbsoluteToLocal(CursorScreenPosition) / Size - FVector2D(0.5, 0.5);
	if (Hint == ETerUIKeyHint::DirectionHorizontal
		|| (Hint == ETerUIKeyHint::DirectionAll && FMath::Abs(Offset.X) > FMath::Abs(Offset.Y)))
	{
		return Offset.X < 0 ? EUINavigation::Left : EUINavigation::Right;
	}
	return Offset.Y < 0 ? EUINavigation::Up : EUINavigation::Down;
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
	if (UTexture2D* Texture = IconOverride.Get())
	{
		if (KeyIcon)
		{
			KeyIcon->SetBrushFromTexture(Texture, false);
			KeyIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		if (KeyText)
		{
			KeyText->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}
	if (InputAction || !PlayerMappingName.IsNone())
	{
		ApplyActionIcon(InputType, GamepadName);
		return;
	}
	if (!KeyIcon) { return; }
	const FSoftObjectPath Path = TerUIKeyIcons::ResolveIconPath(Hint, InputType, GamepadName);
	UTexture2D* Texture = Cast<UTexture2D>(Path.ResolveObject());
	KeyIcon->SetBrushFromTexture(Texture, false);
	if (!Texture && TerUIKeyIcons::IsDirectionHint(Hint))
	{
		RequestIcon(Path);
	}
}

void UTerKeyHintWidget::SetInputAction(UInputAction* Action)
{
	SetInputActionKey(Action, 0);
}

void UTerKeyHintWidget::SetInputActionKey(UInputAction* Action, int32 KeyIndex)
{
	InputAction = Action;
	ActionKeyIndex = FMath::Max(KeyIndex, 0);
	RefreshIcon();
}

void UTerKeyHintWidget::SetPlayerMappingName(FName InMappingName)
{
	PlayerMappingName = InMappingName;
	RefreshIcon();
}

void UTerKeyHintWidget::HandleMappingsRebuilt()
{
	if (InputAction || !PlayerMappingName.IsNone()) RefreshIcon();
}

FSoftObjectPath UTerKeyHintWidget::ResolveActionIcon(const FKey& Key, const FString& GamepadName)
{
	FString Folder = TEXT("Keyboard___Mouse");
	FString Name;
	if (!Key.IsGamepadKey())
	{
		const FString KeyName = Key.GetFName().ToString().ToLower();
		if (KeyName.Len() == 1) Name = TEXT("keyboard_") + KeyName;
		else if (Key == EKeys::SpaceBar) Name = TEXT("keyboard_space");
		else if (Key == EKeys::Enter) Name = TEXT("keyboard_enter");
		else if (Key == EKeys::Escape) Name = TEXT("keyboard_escape");
		else if (Key == EKeys::LeftShift || Key == EKeys::RightShift) Name = TEXT("keyboard_shift");
		else if (Key == EKeys::LeftControl || Key == EKeys::RightControl) Name = TEXT("keyboard_ctrl");
		else if (Key == EKeys::LeftMouseButton) Name = TEXT("mouse_left");
		else if (Key == EKeys::RightMouseButton) Name = TEXT("mouse_right");
		else if (Key == EKeys::MiddleMouseButton) Name = TEXT("mouse_scroll");
		else if (Key == EKeys::Mouse2D) Name = TEXT("mouse_move");
	}
	else
	{
		const bool bPS = TerUIKeyIcons::IsPlayStationGamepad(GamepadName);
		const bool bSwitch = TerUIKeyIcons::IsNintendoGamepad(GamepadName);
		Folder = bPS ? TEXT("PlayStation_Series") : bSwitch ? TEXT("Nintendo_Switch") : TEXT("Xbox_Series");
		if (Key == EKeys::Gamepad_FaceButton_Bottom)
			Name = bPS ? TEXT("playstation_button_cross") : bSwitch ? TEXT("switch_button_b") : TEXT("xbox_button_a");
		else if (Key == EKeys::Gamepad_FaceButton_Right)
			Name = bPS ? TEXT("playstation_button_circle") : bSwitch ? TEXT("switch_button_a") : TEXT("xbox_button_b");
		else if (Key == EKeys::Gamepad_FaceButton_Left)
			Name = bPS ? TEXT("playstation_button_square") : bSwitch ? TEXT("switch_button_y") : TEXT("xbox_button_x");
		else if (Key == EKeys::Gamepad_FaceButton_Top)
			Name = bPS ? TEXT("playstation_button_triangle") : bSwitch ? TEXT("switch_button_x") : TEXT("xbox_button_y");
		else if (Key == EKeys::Gamepad_LeftShoulder)
			Name = bPS ? TEXT("playstation_trigger_l1") : bSwitch ? TEXT("switch_button_l") : TEXT("xbox_lb");
		else if (Key == EKeys::Gamepad_RightShoulder)
			Name = bPS ? TEXT("playstation_trigger_r1") : bSwitch ? TEXT("switch_button_r") : TEXT("xbox_rb");
		else if (Key == EKeys::Gamepad_LeftTrigger || Key == EKeys::Gamepad_LeftTriggerAxis)
			Name = bPS ? TEXT("playstation_trigger_l2") : bSwitch ? TEXT("switch_button_zl") : TEXT("xbox_lt");
		else if (Key == EKeys::Gamepad_RightTrigger || Key == EKeys::Gamepad_RightTriggerAxis)
			Name = bPS ? TEXT("playstation_trigger_r2") : bSwitch ? TEXT("switch_button_zr") : TEXT("xbox_rt");
		else if (Key == EKeys::Gamepad_Left2D)
			Name = bPS ? TEXT("playstation_stick_l") : bSwitch ? TEXT("switch_stick_l") : TEXT("xbox_stick_l");
		else if (Key == EKeys::Gamepad_Right2D)
			Name = bPS ? TEXT("playstation_stick_r") : bSwitch ? TEXT("switch_stick_r") : TEXT("xbox_stick_r");
	}
	return Name.IsEmpty() ? FSoftObjectPath() : FSoftObjectPath(FString::Printf(
		TEXT("/Game/Ter/UI/Foundation/Texture/Controller_Icon/%s/Default/%s.%s"), *Folder, *Name, *Name));
}

void UTerKeyHintWidget::ApplyActionIcon(ECommonInputType InputType, const FString& GamepadName)
{
	const ULocalPlayer* Player = GetOwningLocalPlayer();
	const auto* Input = Player ? Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	FKey Key;
	if (Input && !PlayerMappingName.IsNone())
	{
		const UEnhancedInputUserSettings* Settings = Input->GetUserSettings();
		const UEnhancedPlayerMappableKeyProfile* Profile = Settings ? Settings->GetActiveKeyProfile() : nullptr;
		const FKeyMappingRow* Row = Profile ? Profile->FindKeyMappingRow(PlayerMappingName) : nullptr;
		int32 BestSlot = MAX_int32;
		if (Row)
		{
			for (const FPlayerKeyMapping& Mapping : Row->Mappings)
			{
				const FKey& Bound = Mapping.GetCurrentKey().IsValid() ? Mapping.GetCurrentKey() : Mapping.GetDefaultKey();
				const int32 MappingSlot = static_cast<int32>(Mapping.GetSlot());
				if (MappingSlot < BestSlot && Bound.IsValid() && !Bound.IsTouch()
					&& Bound.IsGamepadKey() == (InputType == ECommonInputType::Gamepad))
				{
					BestSlot = MappingSlot;
					Key = Bound;
				}
			}
		}
	}
	else if (Input && InputAction)
	{
		TArray<FKey> Keys;
		TerUIKeyIcons::GetActionKeys(Input->QueryKeysMappedToAction(InputAction), InputType == ECommonInputType::Gamepad, Keys);
		if (Keys.IsValidIndex(ActionKeyIndex))
		{
			Key = Keys[ActionKeyIndex];
		}
	}
	// Extra keys of a multi-key action (W A S D) take no room on a device that has fewer keys (one stick).
	if (ActionKeyIndex > 0)
	{
		SetVisibility(Key.IsValid() ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		if (!Key.IsValid())
		{
			return;
		}
	}
	const FSoftObjectPath Path = ResolveActionIcon(Key, GamepadName);
	UTexture2D* Texture = Cast<UTexture2D>(Path.ResolveObject());
	if (KeyIcon)
	{
		KeyIcon->SetBrushFromTexture(Texture, false);
		KeyIcon->SetVisibility(Texture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	// --- 설명 문구는 키 아이콘 로딩과 관계없이 유지하고, 빈 라벨만 키 이름 대체 표시에 쓴다.
	if (KeyLabel && !Label.IsEmpty())
	{
		KeyLabel->SetText(Label);
		KeyLabel->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	UCommonTextBlock* FallbackText = KeyText ? KeyText.Get()
		: (Label.IsEmpty() && !PlayerMappingName.IsNone() ? KeyLabel.Get() : nullptr);
	if (FallbackText)
	{
		FallbackText->SetText(Key.IsValid() ? FText::FromString(FString::Printf(TEXT("[%s]"), *Key.GetDisplayName().ToString()))
			: NSLOCTEXT("TerKeyHint", "Unassigned", "[—]"));
		FallbackText->SetVisibility(Texture ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	if (!Texture)
	{
		RequestIcon(Path);
	}
}

void UTerKeyHintWidget::RequestIcon(const FSoftObjectPath& Path)
{
	if (!Path.IsValid() || RequestedIcon == Path)
	{
		return;
	}
	if (IconLoadHandle)
	{
		IconLoadHandle->CancelHandle();
	}
	RequestedIcon = Path;
	IconLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
		FStreamableDelegate::CreateUObject(this, &ThisClass::RefreshIcon));
}
