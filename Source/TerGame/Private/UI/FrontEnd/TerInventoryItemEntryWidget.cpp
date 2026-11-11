#include "UI/FrontEnd/TerInventoryItemEntryWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "CoreGlobals.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Items/Fragment/TerItemFragment_UI.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "MVVMSubsystem.h"
#include "View/MVVMView.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"

UTerInventoryItemEntryWidget* UTerInventoryItemEntryWidget::FindModuleEntryContent(const UUserWidget& Host)
{
    if (Host.WidgetTree)
    {
        TArray<UWidget*> Widgets;
        Host.WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            if (UTerInventoryItemEntryWidget* Entry = Cast<UTerInventoryItemEntryWidget>(Widget))
            {
                return Entry;
            }
        }
    }
    return nullptr;
}

UTextBlock* UTerInventoryItemEntryWidget::GetItemNameText() const
{
    return CommonTextBlock_32 ? CommonTextBlock_32.Get()
        : Cast<UTextBlock>(GetWidgetFromName(GET_MEMBER_NAME_CHECKED(ThisClass, CommonTextBlock_32)));
}

UImage* UTerInventoryItemEntryWidget::GetItemIconImage() const
{
    return SocketIcon ? SocketIcon.Get()
        : Cast<UImage>(GetWidgetFromName(GET_MEMBER_NAME_CHECKED(ThisClass, SocketIcon)));
}

void UTerInventoryItemEntryWidget::SetItemDisplayState(bool bSelected, bool bEquipped)
{
    bEntrySelected = bSelected;
    bEntryEquipped = bEquipped;
    RefreshItemStyle();
}

void UTerInventoryItemEntryWidget::NativeOnInitialized()
{
    // --- 외부 목록 행의 데이터와 애니메이션은 내부 공통 엔트리의 표시 요소를 사용한다.
    CommonTextBlock_32 = GetItemNameText();
    SocketIcon = GetItemIconImage();
    if (UTerInventoryItemEntryWidget* Content = (!CommonTextBlock_32 || !SocketIcon)
        ? FindModuleEntryContent(*this) : nullptr)
    {
        if (!CommonTextBlock_32)
        {
            CommonTextBlock_32 = Content->GetItemNameText();
        }
        if (!SocketIcon)
        {
            SocketIcon = Content->GetItemIconImage();
        }
    }
    Super::NativeOnInitialized();
}

void UTerInventoryItemEntryWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
    IUserObjectListEntry::NativeOnListItemObjectSet(ListItemObject);
    bHasName = false;
    bEntrySelected = false;
    bEntryEquipped = false;
    RefreshItemStyle();
    const UTerItemEntryViewModel* Entry = Cast<UTerItemEntryViewModel>(ListItemObject);
    ApplyItemIcon(Entry ? Entry->ItemInstance.Get() : Cast<UTerItemInstance>(ListItemObject));
    if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(this))
    {
        TScriptInterface<INotifyFieldValueChanged> Source;
        Source.SetObject(Cast<UTerItemEntryViewModel>(ListItemObject));
        Source.SetInterface(Cast<INotifyFieldValueChanged>(Source.GetObject()));
        View->SetViewModel(TEXT("TerItemEntryViewModel"), Source);
    }
    ReplayItemEntrance();
}

void UTerInventoryItemEntryWidget::NativeOnEntryReleased()
{
    CancelItemEntrance();
    CancelItemIconLoad();
    RestoreDefaultIcon();
    if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(this))
    {
        View->SetViewModel(TEXT("TerItemEntryViewModel"), TScriptInterface<INotifyFieldValueChanged>());
    }
    bHasName = false;
    bEntrySelected = false;
    bEntryEquipped = false;
    RefreshItemStyle();
    IUserListEntry::NativeOnEntryReleased();
}

void UTerInventoryItemEntryWidget::ApplyItemName(const FText& Name)
{
    if (!CommonTextBlock_32 || (bHasName && DisplayedName.EqualTo(Name)))
    {
        return;
    }
    bHasName = true;
    DisplayedName = Name;
    CommonTextBlock_32->SetText(Name);
    UTerUIEffectLibrary::RevealWidgetText(this, CommonTextBlock_32, TextReveal, 0.05f);
}

void UTerInventoryItemEntryWidget::NativeConstruct()
{
    Super::NativeConstruct();
    RefreshItemStyle();
}

void UTerInventoryItemEntryWidget::NativeOnItemSelectionChanged(bool bIsSelected)
{
    IUserListEntry::NativeOnItemSelectionChanged(bIsSelected);
    if (bEntrySelected != bIsSelected)
    {
        bEntrySelected = bIsSelected;
        RefreshItemStyle();
    }
}

void UTerInventoryItemEntryWidget::ApplyEquippedState(bool bEquipped)
{
    if (bEntryEquipped != bEquipped)
    {
        bEntryEquipped = bEquipped;
        RefreshItemStyle();
    }
}

// --- 목록과 정보 카드가 공유하는 아이콘 -----------------------------
TSoftObjectPtr<UTexture2D> UTerInventoryItemEntryWidget::ResolveItemIcon(const UTerItemInstance* Item) const
{
    const UTerItemDefinition* Definition = IsValid(Item) ? Item->GetDefinition() : nullptr;
    if (!Definition)
    {
        return {};
    }
    const UTerItemFragment_UI* UI = Definition->FindFragment<UTerItemFragment_UI>();
    return UI ? UI->Icon : TSoftObjectPtr<UTexture2D>();
}

void UTerInventoryItemEntryWidget::ApplyItemIcon(UTerItemInstance* Item)
{
    if (!SocketIcon)
    {
        SocketIcon = GetItemIconImage();
    }
    if (!SocketIcon)
    {
        return;
    }
    if (!bDefaultIconCached)
    {
        DefaultIconBrush = SocketIcon->GetBrush();
        bDefaultIconCached = true;
    }
    const TSoftObjectPtr<UTexture2D> Icon = ResolveItemIcon(Item);
    if (RequestedIcon == Icon)
    {
        return;
    }
    CancelItemIconLoad();
    RestoreDefaultIcon();
    RequestedIcon = Icon;
    if (Icon.IsNull())
    {
        return;
    }
    if (UTexture2D* Texture = Icon.Get())
    {
        SocketIcon->SetBrushFromTexture(Texture, false);
        return;
    }
    IconLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Icon.ToSoftObjectPath(),
        FStreamableDelegate::CreateUObject(this, &ThisClass::HandleItemIconLoaded,
            IconRequestRevision, Icon.ToSoftObjectPath()));
}

void UTerInventoryItemEntryWidget::HandleItemIconLoaded(uint64 Revision, FSoftObjectPath IconPath)
{
    if (Revision != IconRequestRevision || IconPath != RequestedIcon.ToSoftObjectPath())
    {
        return;
    }
    if (SocketIcon)
    {
        if (UTexture2D* Texture = RequestedIcon.Get())
        {
            SocketIcon->SetBrushFromTexture(Texture, false);
        }
    }
    IconLoadHandle.Reset();
}

void UTerInventoryItemEntryWidget::CancelItemIconLoad()
{
    ++IconRequestRevision;
    if (IconLoadHandle)
    {
        IconLoadHandle->CancelHandle();
        IconLoadHandle.Reset();
    }
    RequestedIcon.Reset();
}

void UTerInventoryItemEntryWidget::RestoreDefaultIcon()
{
    if (SocketIcon && bDefaultIconCached)
    {
        SocketIcon->SetBrush(DefaultIconBrush);
    }
}

void UTerInventoryItemEntryWidget::NativeDestruct()
{
    CancelItemEntrance();
    CancelItemIconLoad();
    RestoreDefaultIcon();
    Super::NativeDestruct();
}

// --- 왼쪽 16픽셀에서 시작하는 순차 등장 -----------------------------
void UTerInventoryItemEntryWidget::ReplayItemEntrance()
{
    StartItemEntrance({});
}

void UTerInventoryItemEntryWidget::PlayStaggeredItemEntrance(int32 VisibleIndex)
{
    StartItemEntrance(VisibleIndex * FMath::Max(0.0f, EntranceStaggerInterval));
}

void UTerInventoryItemEntryWidget::StartItemEntrance(TOptional<float> Delay)
{
    CancelItemEntrance();
    EntranceHomeTranslation = GetRenderTransform().Translation;
    EntranceHomeOpacity = GetRenderOpacity();
    if (IsDesignTime() || EntranceSlideDuration <= 0.0f || EntranceSlideDistance <= 0.0f)
    {
        return;
    }
    bEntranceHomeCaptured = true;
    EntranceFrame = Delay.IsSet() ? MAX_uint64 : GFrameCounter;
    EntranceElapsed = 0.0f;
    EntranceDelay = Delay;
    SetRenderTranslation(EntranceHomeTranslation - FVector2D(EntranceSlideDistance, 0.0f));
    SetRenderOpacity(0.0f);
    EntranceTicker = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateUObject(this, &ThisClass::TickItemEntrance));
}

float UTerInventoryItemEntryWidget::GetItemEntranceDelay() const
{
    const UListView* List = Cast<UListView>(GetOwningListView());
    if (!List)
    {
        return 0.0f;
    }
    const int32 ItemIndex = List->GetIndexForItem(GetListItem<UObject>());
    int32 EarlierEntries = 0;
    // --- 현재 보이는 같은 생성 묶음만 센다. 전체 인벤토리 인덱스를 지연으로 사용하지 않는다.
    for (const UUserWidget* Widget : List->GetDisplayedEntryWidgets())
    {
        const UTerInventoryItemEntryWidget* Entry = Cast<UTerInventoryItemEntryWidget>(Widget);
        if (Entry && Entry->EntranceFrame == EntranceFrame)
        {
            const int32 OtherIndex = List->GetIndexForItem(Entry->GetListItem<UObject>());
            if (OtherIndex != INDEX_NONE && OtherIndex < ItemIndex)
            {
                ++EarlierEntries;
            }
        }
    }
    return EarlierEntries * FMath::Max(0.0f, EntranceStaggerInterval);
}

bool UTerInventoryItemEntryWidget::TickItemEntrance(float DeltaTime)
{
    if (!EntranceDelay.IsSet())
    {
        EntranceDelay = GetItemEntranceDelay();
    }
    EntranceElapsed += FMath::Max(0.0f, DeltaTime);
    const float MoveTime = EntranceElapsed - EntranceDelay.GetValue();
    if (MoveTime < 0.0f)
    {
        return true;
    }
    const float Progress = EntranceSlideDuration > 0.0f
        ? FMath::Clamp(MoveTime / EntranceSlideDuration, 0.0f, 1.0f) : 1.0f;
    const float Alpha = FAlphaBlend::AlphaToBlendOption(Progress, EntranceBlend);
    if (GetRenderOpacity() != EntranceHomeOpacity)
    {
        SetRenderOpacity(EntranceHomeOpacity);
    }
    SetRenderTranslation(EntranceHomeTranslation - FVector2D(EntranceSlideDistance * (1.0f - Alpha), 0.0f));
    if (Progress >= 1.0f)
    {
        EntranceTicker.Reset();
        bEntranceHomeCaptured = false;
        return false;
    }
    return true;
}

void UTerInventoryItemEntryWidget::CancelItemEntrance()
{
    if (EntranceTicker.IsValid())
    {
        FTSTicker::RemoveTicker(EntranceTicker);
        EntranceTicker.Reset();
    }
    if (bEntranceHomeCaptured)
    {
        SetRenderTranslation(EntranceHomeTranslation);
        SetRenderOpacity(EntranceHomeOpacity);
    }
    bEntranceHomeCaptured = false;
    EntranceDelay.Reset();
    EntranceFrame = MAX_uint64;
}
