#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "Styling/SlateBrush.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "UI/Foundation/TerUITextRevealExtension.h"
#include "MVVMViewModelBase.h"
#include "TerInventoryModuleSocketItem.generated.h"

class UTerEquipmentSlotViewModel;

// --- 소켓 배경 전용 ViewModel이다. 아이콘에는 적용하지 않는다. -----------------------------
UCLASS(BlueprintType)
class TERGAME_API UTerInventorySocketStyleViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    void UpdateBackground(const FLinearColor& Color);

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Socket|Colors")
    FLinearColor BackgroundColor = FLinearColor::White;
};

// --- BP가 작성하는 표시용 소켓. 실제 장착 데이터와 구분하며 위젯 배치는 포함하지 않는다.
USTRUCT(BlueprintType)
struct FTerInventoryModuleSocketDefinition
{
    GENERATED_BODY()

    // --- 소켓 이름/로마 숫자. 아이콘을 쓰는 소켓에서는 툴팁과 접근성 이름으로도 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Socket")
    FText Label;

    // --- 소켓 표시 아이콘. 비어 있으면 BP에서 Label을 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Socket")
    FSlateBrush Icon;

    // --- 오른쪽 추가 모듈칸 수. 0이면 빈 목록이며 이후 양수로 늘릴 수 있다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Socket", meta=(ClampMin="0"))
    int32 AdditionalModuleSlots = 1;
};

// --- 추가 모듈칸 ListView의 항목 식별자. 추상 UObject 대신 생성 가능한 표시 데이터를 사용한다.
UCLASS()
class TERGAME_API UTerInventoryAdditionalModuleSlotItem : public UObject
{
    GENERATED_BODY()
};

// --- ListView에 공급하는 소켓 표시 데이터. 실제 아이템 장착을 수행하지 않는다.
UCLASS(BlueprintType)
class TERGAME_API UTerInventoryModuleSocketItem : public UObject
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadOnly, Category="Socket")
    FTerInventoryModuleSocketDefinition Definition;

    UPROPERTY(BlueprintReadOnly, Category="Socket")
    int32 SocketIndex = INDEX_NONE;

    // --- 실제 장착 위치. 캐릭터 부위만 장비 ViewModel의 유효 슬롯에서 연결한다.
    UPROPERTY(BlueprintReadOnly, Category="Socket")
    FTerEquipmentSlot EquipmentSlot;

    // --- 기존 장비 슬롯의 FieldNotify를 구독해 장착 변경을 반영한다.
    UPROPERTY(Transient, NonTransactional, BlueprintReadOnly, Category="Socket")
    TObjectPtr<UTerEquipmentSlotViewModel> SlotViewModel;

    UPROPERTY(BlueprintReadOnly, Category="Socket")
    TArray<TObjectPtr<UObject>> AdditionalSlots;
};

// --- 목록 데이터·선택을 BP에 전달하고 행별 재생 시점을 관리한다. 외형과 애니메이션은 BP가 구성한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryModuleSocketEntryWidget : public UUserWidget, public IUserObjectListEntry
{
    GENERATED_BODY()

public:
    // --- BP의 WGA_Open을 SocketIndex 순서 지연 후 재생한다. 항목이 설정될 때 자동으로 호출된다.
    UFUNCTION(BlueprintCallable, Category="Socket|Animation")
    void PlaySocketOpen();

    // --- BP의 WGA_Close를 SocketIndex 순서 지연 후 재생한다. 진행 중인 Open은 중단한다.
    UFUNCTION(BlueprintCallable, Category="Socket|Animation")
    void PlaySocketClose();

    // --- 순서 지연을 포함한 Close 종료 시간(초). 목록 숨김 시점 계산에 사용한다.
    UFUNCTION(BlueprintPure, Category="Socket|Animation")
    float GetSocketCloseEndTime() const;

    // --- 선택 표시가 따라갈 BP 모듈 칸. 크기와 배치는 Designer 값 그대로 읽는다.
    UWidget* GetSelectionAnchor() const;

    // --- 목록이 닫히거나 엔트리가 재사용될 때 이전 표시를 종료한다.
    void CancelSocketPresentation();

protected:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Socket|Colors",
        meta=(ToolTip="선택 중인 소켓의 배경색입니다. 장착 여부보다 우선합니다."))
    FLinearColor SelectedBackgroundColor = FLinearColor(0.18f, 0.78f, 0.34f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Socket|Colors",
        meta=(ToolTip="아이템이 장착된 소켓의 배경색입니다."))
    FLinearColor EquippedBackgroundColor = FLinearColor(0.18f, 0.55f, 1.0f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Socket|Colors",
        meta=(ToolTip="아이템이 없는 소켓의 배경색입니다."))
    FLinearColor EmptyBackgroundColor = FLinearColor::White;

    UPROPERTY(EditDefaultsOnly, Category="Socket|Binding",
        meta=(ToolTip="소켓 WBP에 배치한 Manual ViewModel 소스 이름입니다."))
    FName SocketStyleViewModelName = TEXT("SocketStyle");

    // --- 소켓 라벨 복호화. 행별 생성 지연은 StaggerInterval을 함께 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Socket|Text Reveal")
    FTerUITextRevealSettings TextReveal;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional), Category="Socket|Text Reveal")
    TObjectPtr<UTextBlock> SocketLabel;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UWidget> MainSocketSize;

    // --- 소켓 순서별 연출 시작 간격(초). SocketIndex × 값만큼 늦게 시작하며 0이면 동시에 재생한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Socket|Animation", meta=(ClampMin="0", Units="s"))
    float StaggerInterval = 0.05f;

    UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
    TObjectPtr<UWidgetAnimation> WGA_Open;

    UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
    TObjectPtr<UWidgetAnimation> WGA_Close;

    virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;
    virtual void NativeOnInitialized() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeOnEntryReleased() override;
    virtual void NativeOnItemSelectionChanged(bool bIsSelected) override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

    UFUNCTION(BlueprintImplementableEvent, Category="Socket")
    void PresentSocketItem(UTerInventoryModuleSocketItem* Item);

    UFUNCTION(BlueprintImplementableEvent, Category="Socket")
    void PresentSocketSelection(bool bIsSelected);

private:
    void BindSlotViewModel(UTerEquipmentSlotViewModel* SlotModel);
    void RefreshBackgroundColor();
    void HandleEquippedItemChanged(UObject* Source, UE::FieldNotification::FFieldId Field);

    UPROPERTY(Transient, NonTransactional)
    TObjectPtr<UTerInventorySocketStyleViewModel> SocketStyleViewModel;

    UPROPERTY(Transient, NonTransactional)
    TObjectPtr<UTerInventoryModuleSocketItem> CurrentSocketItem;

    TWeakObjectPtr<UTerEquipmentSlotViewModel> BoundSlotViewModel;
    bool bSocketSelected = false;

    void PlaySocketAnimation(UWidgetAnimation* Animation, UWidgetAnimation* Interrupted);
    float GetSocketAnimationDelay() const;

    // 메뉴 일시정지 중에도 위젯 Tick으로 지연을 센다. 새 재생 요청은 이전 예약을 교체한다.
    UPROPERTY(Transient)
    TObjectPtr<UWidgetAnimation> PendingAnimation;

    float PendingDelay = 0.0f;
    int32 SocketIndex = 0;
};
