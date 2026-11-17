#include "UI/FrontEnd/TerSettingsKeyBindingRow.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/FrontEnd/TerMainMenuWidget.h"

UTerSettingsKeyBindButton* UTerSettingsKeyBindingRow::GetKeyButton(int32 SlotIndex) const
{
    return SlotIndex == 0 ? KeyBindingMainButton.Get() : SlotIndex == 1 ? KeyBindingSubButton.Get() : nullptr;
}

UTextBlock* UTerSettingsKeyBindingRow::GetKeyText(int32 SlotIndex) const
{
    return SlotIndex == 0 ? KeyBindingMain.Get() : SlotIndex == 1 ? KeyBindingSub.Get() : nullptr;
}

UWidgetAnimation* UTerSettingsKeyBindingRow::GetHoverAnimation(int32 SlotIndex) const
{
    return SlotIndex == 0 ? WGA_MainHover.Get() : SlotIndex == 1 ? WGA_SubHover.Get() : nullptr;
}

void UTerSettingsKeyBindingRow::NativePreConstruct()
{
    Super::NativePreConstruct();
    // --- 버튼은 포커스·클릭 영역만 담당한다. 배경은 WBP의 이미지와 호버 애니메이션이 그린다.
    for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
    {
        if (UTerSettingsKeyBindButton* Button = GetKeyButton(SlotIndex))
        {
            FButtonStyle Style = Button->GetStyle();
            for (FSlateBrush* Brush : {&Style.Normal, &Style.Hovered, &Style.Pressed, &Style.Disabled})
            {
                Brush->DrawAs = ESlateBrushDrawType::NoDrawType;
            }
            Style.NormalPadding = FMargin(0.0f);
            Style.PressedPadding = FMargin(0.0f);
            Button->SetStyle(Style);
            Button->SetBackgroundColor(FLinearColor::White);
        }
    }
}

void UTerSettingsKeyBindingRow::NativeConstruct()
{
    Super::NativeConstruct();
    for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
    {
        if (UTerSettingsKeyBindButton* Button = GetKeyButton(SlotIndex))
        {
            Button->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleKeyHoverChanged);
            Button->OnUnhovered.AddUniqueDynamic(this, &ThisClass::HandleKeyHoverChanged);
        }
        bFocused[SlotIndex] = bHeld[SlotIndex] = bExpanded[SlotIndex] = false;
        // --- 접힌 상태(애니메이션 0초)에서 시작한다. 디자이너에서는 배경을 그대로 보여 준다.
        if (IsDesignTime())
        {
            continue;
        }
        if (UWidgetAnimation* Animation = GetHoverAnimation(SlotIndex))
        {
            // --- 역재생의 시작 위치는 끝에서 잰다. 전체 길이만큼 건너뛰면 0초 값만 적용하고 바로 끝난다.
            PlayAnimation(Animation, Animation->GetEndTime(), 1, EUMGSequencePlayMode::Reverse);
        }
        else if (UImage* Image = SlotIndex == 0 ? KeyBindingMainImage.Get() : KeyBindingSubImage.Get())
        {
            Image->SetRenderScale(FVector2D(0.0f, Image->GetRenderTransform().Scale.Y));
        }
    }
}

void UTerSettingsKeyBindingRow::NativeDestruct()
{
    for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
    {
        if (IconLoadHandles[SlotIndex].IsValid())
        {
            IconLoadHandles[SlotIndex]->CancelHandle();
            IconLoadHandles[SlotIndex].Reset();
        }
        if (UTerSettingsKeyBindButton* Button = GetKeyButton(SlotIndex))
        {
            Button->OnHovered.RemoveDynamic(this, &ThisClass::HandleKeyHoverChanged);
            Button->OnUnhovered.RemoveDynamic(this, &ThisClass::HandleKeyHoverChanged);
        }
    }
    Super::NativeDestruct();
}

void UTerSettingsKeyBindingRow::NativeOnFocusChanging(const FWeakWidgetPath& PreviousFocusPath,
    const FWidgetPath& NewWidgetPath, const FFocusEvent& InFocusEvent)
{
    Super::NativeOnFocusChanging(PreviousFocusPath, NewWidgetPath, InFocusEvent);
    // --- 키보드·패드 탐색으로 고른 칸도 마우스 호버와 같은 연출을 사용한다.
    for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
    {
        const UTerSettingsKeyBindButton* Button = GetKeyButton(SlotIndex);
        const TSharedPtr<SWidget> ButtonWidget = Button ? Button->GetCachedWidget() : nullptr;
        bFocused[SlotIndex] = ButtonWidget.IsValid() && NewWidgetPath.ContainsWidget(ButtonWidget.Get());
        RefreshSlot(SlotIndex);
    }
}

void UTerSettingsKeyBindingRow::HandleKeyHoverChanged()
{
    for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
    {
        RefreshSlot(SlotIndex);
    }
}

void UTerSettingsKeyBindingRow::SetKeyHeld(int32 SlotIndex, bool bInHeld)
{
    if (SlotIndex >= 0 && SlotIndex < SlotCount)
    {
        bHeld[SlotIndex] = bInHeld;
        RefreshSlot(SlotIndex);
    }
}

void UTerSettingsKeyBindingRow::RefreshSlot(int32 SlotIndex)
{
    const UTerSettingsKeyBindButton* Button = GetKeyButton(SlotIndex);
    const bool bActive = (Button && Button->IsHovered()) || bFocused[SlotIndex] || bHeld[SlotIndex];
    if (bActive == bExpanded[SlotIndex])
    {
        return;
    }
    bExpanded[SlotIndex] = bActive;
    // --- 진행 중인 재생 위치에서 방향만 바꿔 왼쪽→오른쪽 확장과 역방향 축소가 끊기지 않게 한다.
    if (UWidgetAnimation* Animation = GetHoverAnimation(SlotIndex))
    {
        if (bActive)
        {
            PlayAnimationForward(Animation);
        }
        else
        {
            PlayAnimationReverse(Animation);
        }
    }
    else if (UImage* Image = SlotIndex == 0 ? KeyBindingMainImage.Get() : KeyBindingSubImage.Get())
    {
        Image->SetRenderScale(FVector2D(bActive ? 1.0f : 0.0f, Image->GetRenderTransform().Scale.Y));
    }
}

void UTerSettingsKeyBindingRow::SetActionLabel(const FText& Text, bool bWarning)
{
    if (!KeyBindingCategory)
    {
        return;
    }
    if (!NormalLabelColor.IsSet())
    {
        NormalLabelColor = KeyBindingCategory->GetColorAndOpacity();
    }
    KeyBindingCategory->SetText(Text);
    KeyBindingCategory->SetColorAndOpacity(bWarning ? FSlateColor(WarningColor) : NormalLabelColor.GetValue());
}

UImage* UTerSettingsKeyBindingRow::GetKeyIcon(int32 SlotIndex) const
{
    return SlotIndex == 0 ? KeyBindingMainIcon.Get() : SlotIndex == 1 ? KeyBindingSubIcon.Get() : nullptr;
}

void UTerSettingsKeyBindingRow::SetKey(int32 SlotIndex, const FKey& Key, const FString& GamepadName)
{
    if (SlotIndex < 0 || SlotIndex >= SlotCount)
    {
        return;
    }
    if (UTextBlock* KeyText = GetKeyText(SlotIndex))
    {
        KeyText->SetText(Key.IsValid() ? Key.GetDisplayName() : NSLOCTEXT("Ter.FrontEnd", "UnassignedKey", "미할당"));
    }
    if (IconLoadHandles[SlotIndex].IsValid())
    {
        IconLoadHandles[SlotIndex]->CancelHandle();
        IconLoadHandles[SlotIndex].Reset();
    }
    const FSoftObjectPath Path = Key.IsValid() && GetKeyIcon(SlotIndex)
        ? UTerKeyHintWidget::ResolveActionIcon(Key, GamepadName) : FSoftObjectPath();
    UTexture2D* Texture = Cast<UTexture2D>(Path.ResolveObject());
    ApplyKeyIcon(SlotIndex, Texture);
    if (!Texture && Path.IsValid())
    {
        // --- 로딩 동안은 텍스트로 표시하고, 완료되면 아이콘으로 바꾼다.
        IconLoadHandles[SlotIndex] = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
            FStreamableDelegate::CreateWeakLambda(this, [this, SlotIndex, Path]()
            {
                IconLoadHandles[SlotIndex].Reset();
                ApplyKeyIcon(SlotIndex, Cast<UTexture2D>(Path.ResolveObject()));
            }));
    }
}

void UTerSettingsKeyBindingRow::ApplyKeyIcon(int32 SlotIndex, UTexture2D* Texture)
{
    UImage* Icon = GetKeyIcon(SlotIndex);
    UTextBlock* KeyText = GetKeyText(SlotIndex);
    if (Icon)
    {
        if (Texture)
        {
            Icon->SetBrushFromTexture(Texture, false);
            Icon->SetDesiredSizeOverride(KeyIconSize);
        }
        Icon->SetVisibility(Texture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }
    if (KeyText)
    {
        KeyText->SetVisibility(Icon && Texture ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    }
}
