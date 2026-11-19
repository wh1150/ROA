#include "UI/FrontEnd/TerInventoryModuleSocketItem.h"

#include "Components/TextBlock.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

#include "Animation/WidgetAnimation.h"
#include "MVVMSubsystem.h"
#include "View/MVVMView.h"
#include "UI/Viewmodel/TerEquipmentSlotViewModel.h"

void UTerInventorySocketStyleViewModel::UpdateBackground(const FLinearColor& Color)
{
    UE_MVVM_SET_PROPERTY_VALUE(BackgroundColor, Color);
}

void UTerInventoryModuleSocketEntryWidget::NativeOnInitialized()
{
    SocketStyleViewModel = NewObject<UTerInventorySocketStyleViewModel>(this);
    Super::NativeOnInitialized();
}

void UTerInventoryModuleSocketEntryWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(this))
    {
        TScriptInterface<INotifyFieldValueChanged> Source;
        Source.SetObject(SocketStyleViewModel);
        Source.SetInterface(SocketStyleViewModel);
        View->SetViewModel(SocketStyleViewModelName, Source);
    }
    BindSlotViewModel(CurrentSocketItem ? CurrentSocketItem->SlotViewModel.Get() : nullptr);
    RefreshBackgroundColor();
}

void UTerInventoryModuleSocketEntryWidget::NativeDestruct()
{
    CancelSocketPresentation();
    BindSlotViewModel(nullptr);
    if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(this))
    {
        View->SetViewModel(SocketStyleViewModelName, {});
    }
    Super::NativeDestruct();
}

void UTerInventoryModuleSocketEntryWidget::BindSlotViewModel(UTerEquipmentSlotViewModel* SlotModel)
{
    if (BoundSlotViewModel.Get() == SlotModel)
    {
        return;
    }
    if (BoundSlotViewModel.IsValid())
    {
        BoundSlotViewModel->RemoveAllFieldValueChangedDelegates(this);
    }
    BoundSlotViewModel = SlotModel;
    if (SlotModel)
    {
        SlotModel->AddFieldValueChangedDelegate(
            UTerEquipmentSlotViewModel::FFieldNotificationClassDescriptor::EquippedItem,
            INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(
                this, &ThisClass::HandleEquippedItemChanged));
    }
}

void UTerInventoryModuleSocketEntryWidget::RefreshBackgroundColor()
{
    if (SocketStyleViewModel)
    {
        const bool bEquipped = BoundSlotViewModel.IsValid() && BoundSlotViewModel->EquippedItem;
        SocketStyleViewModel->UpdateBackground(bSocketSelected ? SelectedBackgroundColor
            : bEquipped ? EquippedBackgroundColor : EmptyBackgroundColor);
    }
}

void UTerInventoryModuleSocketEntryWidget::HandleEquippedItemChanged(
    UObject* Source, UE::FieldNotification::FFieldId Field)
{
    RefreshBackgroundColor();
}

UWidget* UTerInventoryModuleSocketEntryWidget::GetSelectionAnchor() const
{
    return MainSocketSize ? MainSocketSize.Get() : const_cast<ThisClass*>(this);
}

void UTerInventoryModuleSocketEntryWidget::PlaySocketOpen()
{
    PlaySocketAnimation(WGA_Open, WGA_Close);
    if (SocketLabel && SocketLabel->IsVisible())
    {
        UTerUIEffectLibrary::RevealWidgetText(this, SocketLabel, TextReveal, GetSocketAnimationDelay());
    }
}

void UTerInventoryModuleSocketEntryWidget::PlaySocketClose()
{
    PlaySocketAnimation(WGA_Close, WGA_Open);
}

float UTerInventoryModuleSocketEntryWidget::GetSocketCloseEndTime() const
{
    return WGA_Close ? GetSocketAnimationDelay() + WGA_Close->GetEndTime() : 0.0f;
}

void UTerInventoryModuleSocketEntryWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
    CancelSocketPresentation();
    IUserObjectListEntry::NativeOnListItemObjectSet(ListItemObject);
    UTerInventoryModuleSocketItem* Item = Cast<UTerInventoryModuleSocketItem>(ListItemObject);
    CurrentSocketItem = Item;
    bSocketSelected = IsListItemSelected();
    BindSlotViewModel(Item ? Item->SlotViewModel.Get() : nullptr);
    SocketIndex = Item ? FMath::Max(Item->SocketIndex, 0) : 0;
    PresentSocketItem(Item);
    RefreshBackgroundColor();
    PlaySocketOpen();
}

void UTerInventoryModuleSocketEntryWidget::NativeOnEntryReleased()
{
    CancelSocketPresentation();
    BindSlotViewModel(nullptr);
    CurrentSocketItem = nullptr;
    bSocketSelected = false;
    RefreshBackgroundColor();
    IUserListEntry::NativeOnEntryReleased();
}

void UTerInventoryModuleSocketEntryWidget::CancelSocketPresentation()
{
    PendingAnimation = nullptr;
    PendingDelay = 0.0f;
    if (WGA_Open)
    {
        StopAnimation(WGA_Open);
    }
    if (WGA_Close)
    {
        StopAnimation(WGA_Close);
    }
    if (UTerUITextRevealExtension* Reveal = GetExtension<UTerUITextRevealExtension>())
    {
        Reveal->StopAll();
    }
}

void UTerInventoryModuleSocketEntryWidget::NativeOnItemSelectionChanged(bool bIsSelected)
{
    IUserListEntry::NativeOnItemSelectionChanged(bIsSelected);
    PresentSocketSelection(bIsSelected);
    bSocketSelected = bIsSelected;
    RefreshBackgroundColor();
}

void UTerInventoryModuleSocketEntryWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    if (!PendingAnimation)
    {
        return;
    }
    PendingDelay -= DeltaTime;
    if (PendingDelay <= 0.0f)
    {
        UWidgetAnimation* Animation = PendingAnimation;
        PendingAnimation = nullptr;
        PlayAnimation(Animation);
    }
}

void UTerInventoryModuleSocketEntryWidget::PlaySocketAnimation(UWidgetAnimation* Animation,
    UWidgetAnimation* Interrupted)
{
    PendingAnimation = nullptr;
    if (Interrupted)
    {
        StopAnimation(Interrupted);
    }
    if (!Animation)
    {
        return;
    }
    PlayAnimation(Animation);
    const float Delay = GetSocketAnimationDelay();
    if (Delay > 0.0f)
    {
        // 대기 중에는 첫 프레임을 유지해 등장 전 완성 상태가 보이지 않게 한다.
        PauseAnimation(Animation);
        PendingAnimation = Animation;
        PendingDelay = Delay;
    }
}

float UTerInventoryModuleSocketEntryWidget::GetSocketAnimationDelay() const
{
    return SocketIndex * StaggerInterval;
}
