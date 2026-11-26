#include "UI/FrontEnd/TerKeyHintWidget.h"

#include "CommonInputSubsystem.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Button.h"
#include "Components/ProgressBar.h"
#include "Blueprint/WidgetTree.h"
#include "Curves/CurveFloat.h"
#include "CommonTextBlock.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Framework/Application/SlateApplication.h"
#include "InputAction.h"
#include "UserSettings/EnhancedInputUserSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerKeyHintWidget)

namespace TerUIKeyIcons
{
	namespace TerKeyHintWidgetPrivate
	{
		template <typename TIcons>
		FSoftObjectPath GetDeviceIconPath(const TIcons& Icons, ECommonInputType InputType, const FString& GamepadName)
		{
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

		template <typename TIcons>
		void AddDeviceIconPreloadPaths(const TIcons& Icons, TArray<FSoftObjectPath>& OutPaths)
		{
			for (const TSoftObjectPtr<UTexture2D>* Icon : {&Icons.Keyboard, &Icons.Xbox, &Icons.PlayStation, &Icons.Nintendo})
			{
				if (!Icon->IsNull())
				{
					OutPaths.AddUnique(Icon->ToSoftObjectPath());
				}
			}
		}

		FSoftObjectPath FindActionIcon(const UInputAction* Action, ECommonInputType InputType, const FString& GamepadName)
		{
			const FSoftObjectPath ActionPath(Action);
			for (const FTerKeyHintActionIcons& Icons : GetDefault<UTerKeyIconSettings>()->ActionIcons)
			{
				if (Icons.Action.ToSoftObjectPath() == ActionPath)
				{
					return GetDeviceIconPath(Icons, InputType, GamepadName);
				}
			}

			return FSoftObjectPath();
		}

        FSoftObjectPath FindKeyIcon(const FName KeyName, const ECommonInputType InputType, const FString& GamepadName)
        {
            for (const FTerKeyHintKeyIcons& Icons : GetDefault<UTerKeyIconSettings>()->KeyIcons)
            {
                if (Icons.KeyName != KeyName) { continue; }
                return GetDeviceIconPath(Icons, InputType, GamepadName);
            }
            return FSoftObjectPath();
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
        const UTerKeyHintWidget* Defaults = GetDefault<UTerKeyHintWidget>();
        if (IsDirectionHint(Hint))
        {
            for (const FTerDirectionHintIcons& Icons : Defaults->DirectionIcons)
            {
                if (Icons.Hint != Hint) { continue; }
                return GetDeviceIconPath(Icons, InputType, GamepadName);
            }
            return FSoftObjectPath();
        }
        const UTerKeyIconSettings* KeySettings = GetDefault<UTerKeyIconSettings>();
        const TMap<ETerUIKeyHint, FName>& Keys = InputType == ECommonInputType::Gamepad
            ? KeySettings->GamepadHintKeys : KeySettings->KeyboardHintKeys;
        const FName* KeyName = Keys.Find(Hint);
        return KeyName ? FindKeyIcon(*KeyName, InputType, GamepadName) : FSoftObjectPath();
    }

	void GetPreloadPaths(TArray<FSoftObjectPath>& OutPaths)
	{
		const UTerKeyIconSettings* KeySettings = GetDefault<UTerKeyIconSettings>();
		for (const FTerKeyHintKeyIcons& Icons : KeySettings->KeyIcons)
		{
			AddDeviceIconPreloadPaths(Icons, OutPaths);
		}
		for (const FTerKeyHintActionIcons& Icons : KeySettings->ActionIcons)
		{
			AddDeviceIconPreloadPaths(Icons, OutPaths);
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
			AddDeviceIconPreloadPaths(Icons, OutPaths);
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
	ApplyAppearance();
	ApplyProgress();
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

void UTerKeyHintWidget::ApplyAppearance()
{
	if (KeyIcon)
	{
		if (bOverrideIconColor)
		{
			if (!OriginalIconColor.IsSet())
			{
				OriginalIconColor = KeyIcon->GetColorAndOpacity();
			}
			KeyIcon->SetColorAndOpacity(IconColorOverride);
		}
		else if (OriginalIconColor.IsSet())
		{
			KeyIcon->SetColorAndOpacity(OriginalIconColor.GetValue());
			OriginalIconColor.Reset();
		}
	}

	if (Border_102)
	{
		if (bOverrideBackgroundColor)
		{
			if (!OriginalBackgroundColor.IsSet())
			{
				OriginalBackgroundColor = Border_102->GetBrushColor();
			}
			Border_102->SetBrushColor(BackgroundColorOverride);
		}
		else if (OriginalBackgroundColor.IsSet())
		{
			Border_102->SetBrushColor(OriginalBackgroundColor.GetValue());
			OriginalBackgroundColor.Reset();
		}
	}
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
	UTexture2D* Texture = IconOverride.Get();
	if (Texture || !KeyIconOverride.IsNull())
	{
		const FSoftObjectPath OverridePath = KeyIconOverride.ToSoftObjectPath();
		if (!Texture)
		{
			Texture = KeyIconOverride.Get();
			if (!Texture && KeyIcon)
			{
				RequestIcon(OverridePath);
			}
		}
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
	Texture = Cast<UTexture2D>(Path.ResolveObject());
	KeyIcon->SetBrushFromTexture(Texture, false);
	if (!Texture && Path.IsValid())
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
    return TerUIKeyIcons::TerKeyHintWidgetPrivate::FindKeyIcon(Key.GetFName(),
        Key.IsGamepadKey() ? ECommonInputType::Gamepad : ECommonInputType::MouseAndKeyboard, GamepadName);
}

void UTerKeyHintWidget::ApplyActionIcon(ECommonInputType InputType, const FString& GamepadName)
{
	FSoftObjectPath ActionIconPath;
	if (InputAction && PlayerMappingName.IsNone())
	{
		ActionIconPath = TerUIKeyIcons::TerKeyHintWidgetPrivate::FindActionIcon(InputAction.Get(), InputType, GamepadName);
	}

	const bool bUseActionIcon = ActionIconPath.IsValid();
	if (bUseActionIcon && ActionKeyIndex > 0)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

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

	const FSoftObjectPath Path = bUseActionIcon ? ActionIconPath : ResolveActionIcon(Key, GamepadName);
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
	UCommonTextBlock* FallbackText = KeyText.Get();
	if (!FallbackText && KeyLabel && Label.IsEmpty())
	{
		if (bUseActionIcon || !PlayerMappingName.IsNone())
		{
			FallbackText = KeyLabel.Get();
		}
		else
		{
			KeyLabel->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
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

UProgressBar* UTerKeyHintWidget::FindProgressBar()
{
	if (!KeyProgress && WidgetTree)
	{
		WidgetTree->ForEachWidget([this](UWidget* Widget)
		{
			if (!KeyProgress)
			{
				KeyProgress = Cast<UProgressBar>(Widget);
			}
		});
	}
	return KeyProgress;
}

void UTerKeyHintWidget::SetProgress(const float InProgress)
{
	Progress = FMath::Clamp(InProgress, 0.0f, 1.0f);
	ApplyProgress();
}

void UTerKeyHintWidget::ApplyProgress()
{
	const float Curved = ProgressCurve && Progress > 0.0f && Progress < 1.0f ? ProgressCurve->GetFloatValue(Progress) : Progress;
	if (UProgressBar* Bar = FindProgressBar())
	{
		Bar->SetPercent(FMath::Clamp(Curved, 0.0f, 1.0f));
	}
	OnProgressChanged(Progress, Curved);
}
