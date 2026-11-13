#pragma once

#include "Blueprint/UserWidget.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "UI/Foundation/TerUITextRevealExtension.h"
#include "Styling/SlateBrush.h"
#include "AlphaBlend.h"
#include "Containers/Ticker.h"
#include "Misc/Optional.h"
#include "TerInventoryItemEntryWidget.generated.h"

class UTextBlock;
class UImage;
class UBorder;
class UCurveFloat;
class UTexture2D;
class UTerItemInstance;
struct FStreamableHandle;

// --- 표시 소스는 ViewModel을 공유하고 아이콘은 아이템 UI 데이터에서 받는다. 이름·상태 표시는 View Binding이 소유한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryItemEntryWidget : public UUserWidget, public IUserObjectListEntry
{
    GENERATED_BODY()

public:
    // --- DisplayName 바인딩 목적지. 같은 원문 재통지는 진행 중인 복호화를 다시 시작하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Item")
    void ApplyItemName(const FText& Name);

    // --- 항목 ViewModel의 bEquipped 바인딩 목적지. 실제 장착 성공 상태만 표시한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Item")
    void ApplyEquippedState(bool bEquipped);

    UFUNCTION(BlueprintCallable, Category="Inventory|Item|Glitter")
    void ApplySelectedSocketEquipped(bool bEquippedHere);

    // --- 정보 카드와 같은 아이템 UI 아이콘을 표시한다. View Binding에서도 호출할 수 있다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Item|Icons")
    void ApplyItemIcon(UTerItemInstance* Item);

    // --- 현재 목록 행을 왼쪽에서 제자리로 재생한다. 같은 프레임의 새 행은 위에서부터 지연된다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Item|Entrance")
    void ReplayItemEntrance();

    // --- 첫 화면에 표시되는 행의 순서로 시작 간격을 적용한다.
    void PlayStaggeredItemEntrance(int32 VisibleIndex);

    // --- 목록과 정보 카드가 내부의 공통 엔트리를 찾을 때 사용한다.
    static UTerInventoryItemEntryWidget* FindModuleEntryContent(const UUserWidget& Host);
    UTextBlock* GetItemNameText() const;
    UImage* GetItemIconImage() const;
    const UWidget* GetSelectionAnchor() const;

    // --- 정보 카드 헤더에도 공통 엔트리의 장착·선택 색을 적용한다.
    void SetItemDisplayState(bool bSelected, bool bEquipped);
    FLinearColor GetItemStateAccent(bool bEquipped, bool bEquippable) const;
    void ApplyItemBackgroundAccent(const FLinearColor& Accent);
    static void ApplyItemStateMaterial(UImage* Image, const FLinearColor& Accent,
        TOptional<FLinearColor> Background = {});

private:
    // --- 목록 행 등장 연출 -----------------------------
    void StartItemEntrance(TOptional<float> Delay);
    bool TickItemEntrance(float DeltaTime);
    void CancelItemEntrance();
    float GetItemEntranceDelay() const;

    // --- 아이콘 선택과 비동기 로딩 -----------------------------
    TSoftObjectPtr<UTexture2D> ResolveItemIcon(const UTerItemInstance* Item) const;
    void CancelItemIconLoad();
    void HandleItemIconLoaded(uint64 Revision, FSoftObjectPath IconPath);
    void RestoreDefaultIcon();
    void RefreshListItemAccent();
    bool TickSocketGlitter(float DeltaTime);
    void StopSocketGlitter();

public:
    // --- 시작 위치를 왼쪽으로 이동할 거리(UMG 픽셀/Slate 단위). 0이면 이동하지 않는다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item|Entrance", meta=(ClampMin="0"))
    float EntranceSlideDistance = 16.0f;

    // --- 각 행의 이동 시간(초). 0이면 즉시 현재 위치에 표시한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item|Entrance", meta=(ClampMin="0", Units="s"))
    float EntranceSlideDuration = 0.24f;

    // --- 동시에 생성된 행 사이의 시작 간격(초). 스크롤로 단독 생성된 행은 지연하지 않는다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item|Entrance", meta=(ClampMin="0", Units="s"))
    float EntranceStaggerInterval = 0.04f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item|Entrance",
        meta=(ToolTip="행 이동의 보간 방식입니다. 기본 Cubic InOut은 시작과 끝을 부드럽게 처리합니다."))
    EAlphaBlendOption EntranceBlend = EAlphaBlendOption::CubicInOut;

    // --- 기존 목록 배경 MI의 Dot Color에 적용하는 상태색이다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item|Style")
    FLinearColor UnequippedItemAccent = FLinearColor(0.08f, 0.75f, 0.24f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item|Style")
    FLinearColor EquippedItemAccent = FLinearColor(0.10f, 0.40f, 1.0f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item|Style")
    FLinearColor OtherItemAccent = FLinearColor::White;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item|Glitter", meta=(ClampMin="0",ClampMax="1"))
    float GlitterStartOpacity = 0.25f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item|Glitter", meta=(ClampMin="0",ClampMax="1"))
    float GlitterEndOpacity = 1.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item|Glitter", meta=(ClampMin="0.01",Units="s"))
    float GlitterPulseDuration = 0.65f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item|Glitter", meta=(ClampMin="0",Units="s"))
    float GlitterFadeDuration = 0.18f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item|Glitter")
    TObjectPtr<UCurveFloat> GlitterOpacityCurve;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeOnItemSelectionChanged(bool bIsSelected) override;

    // --- 현재 행의 목록 선택 상태. 정보창 확정 선택/장착 데이터와 독립적이다.
    UPROPERTY(BlueprintReadOnly, Category="Inventory|Item")
    bool bEntrySelected = false;

    // --- 장착 표시 상태. 색상 우선순위와 선택 바 디자인은 BP가 결정한다.
    UPROPERTY(BlueprintReadOnly, Category="Inventory|Item")
    bool bEntryEquipped = false;

    // --- 상태 변경 시 한 번 호출한다. BP에서 색상과 선택 바 가시성을 적용한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Inventory|Item")
    void RefreshItemStyle();

    virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;
    virtual void NativeOnEntryReleased() override;

    // --- 기존 BP의 이름 텍스트. 배치·폰트·크기는 Designer가 소유한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Inventory|Item")
    TObjectPtr<UTextBlock> CommonTextBlock_32;

    // --- 기존 WBP 아이콘 Image를 참조한다. 크기·배치는 Designer에서 조정한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Inventory|Item|Icons")
    TObjectPtr<UImage> SocketIcon;

    // --- 목록 항목의 독립 복호화 설정.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory|Text Reveal")
    FTerUITextRevealSettings TextReveal;

private:
    // --- 실행 중에만 코어 ticker를 사용하고 종료·재사용 시 원래 렌더 값을 복원한다.
    FTSTicker::FDelegateHandle EntranceTicker;
    FVector2D EntranceHomeTranslation = FVector2D::ZeroVector;
    float EntranceHomeOpacity = 1.0f;
    float EntranceElapsed = 0.0f;
    TOptional<float> EntranceDelay;
    uint64 EntranceFrame = MAX_uint64;
    bool bEntranceHomeCaptured = false;

    // --- 재활용 항목의 이전 로딩 응답과 텍스처 참조를 정리한다.
    TSharedPtr<FStreamableHandle> IconLoadHandle;
    TSoftObjectPtr<UTexture2D> RequestedIcon;

    UPROPERTY(Transient)
    FSlateBrush DefaultIconBrush;
    UPROPERTY(Transient)
    TObjectPtr<UImage> ListItemBackground;
    UPROPERTY(Transient)
    TObjectPtr<UTerInventoryItemEntryWidget> ListEntryContent;
    UPROPERTY(Transient)
    TObjectPtr<UBorder> ItemGridBorder;
    FLinearColor DefaultItemGridTint = FLinearColor::White;
    UPROPERTY(Transient)
    TObjectPtr<UImage> ItemIconBackground;
    FLinearColor DefaultItemIconBackgroundTint = FLinearColor::White;
    UPROPERTY(Transient)
    TObjectPtr<UBorder> SocketBarGlitter;
    FLinearColor DefaultGlitterTint = FLinearColor::White;
    FTSTicker::FDelegateHandle GlitterTicker;
    float GlitterPulseElapsed = 0.0f;
    float GlitterFadeElapsed = 0.0f;
    float GlitterFadeStartOpacity = 0.0f;
    bool bGlitterActive = false;
    uint64 IconRequestRevision = 0;
    bool bDefaultIconCached = false;
    FText DisplayedName;
    bool bHasName = false;
};
