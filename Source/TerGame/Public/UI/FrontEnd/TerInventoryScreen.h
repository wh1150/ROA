#pragma once

#include "CoreMinimal.h"
#include "Camera/TerCameraComponent.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerInventoryScreen.generated.h"

class UTerInventoryPlayerWidget;
class UTerCameraModifier_InventoryEntry;
class UMaterialInterface;
class ULocalPlayer;
class IInputProcessor;
class UTerTutorialComponent;

namespace TerInventoryScreenPrivate
{
    class FMenuInputProcessor;
}

namespace TerInventoryNavigation
{
    extern const FName PreviousMapping;
    extern const FName NextMapping;
}

// --- 공통 인벤토리 화면의 메뉴 입력·닫기 동작. 몸체 표시는 플레이어 패널이 담당한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryScreen : public UTerUIActivatableWidget
{
    GENERATED_BODY()

public:
    UTerInventoryScreen(const FObjectInitializer& ObjectInitializer);

    // --- 활성화 중 사용할 카메라 모드. 비우면 현재 카메라를 유지한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Camera")
    TSubclassOf<UTerCameraMode> InventoryCameraMode;

    // --- 기본 전신 카메라 프로필. 소켓 상세에서 빈 태그로 복귀할 때도 사용한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Camera",
        meta=(Categories="Ter.Camera.Profile"))
    FGameplayTag InventoryCameraProfile;

    // --- 열린 화면의 카메라 요청만 변경한다. 빈 태그는 기본 전신 프로필로 복귀한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Camera")
    bool SetInventoryCameraProfile(FGameplayTag ProfileTag);

    // --- 상세 화면에서는 전신샷으로 복귀하고 전신샷에서는 메뉴를 닫는다.
    UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category="Inventory|Navigation")
    void RequestInventoryBack();
    virtual void RequestInventoryBack_Implementation();

    // --- 진입 순간 캐릭터 위치에서 퍼지는 배경 효과 MI. 비우면 즉시 진입한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Entry|Material")
    TObjectPtr<UMaterialInterface> EntryBackgroundMaterial;

    // --- 진입 순간 캐릭터 위치에서 설정 반경까지 탈색이 퍼지는 시간(초).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Entry|Timing", meta=(ClampMin="0"))
    float DesaturationDuration = 0.45f;

    // --- 탈색 시작 후 월드 그리드가 뒤따르기까지의 시간(초).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Entry|Timing",
        meta=(ClampMin="0", DisplayName="Grid Reveal Delay"))
    float PixelFillDelay = 0.12f;

    // --- 월드 그리드가 중앙에서 화면 전체로 퍼지는 시간(초).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Entry|Timing",
        meta=(ClampMin="0", DisplayName="Grid Reveal Duration"))
    float PixelFillDuration = 0.45f;

    // --- 탈색과 월드 그리드가 모두 끝난 후 내용 표시 전 추가 대기 시간(초).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Entry|Timing", meta=(ClampMin="0"))
    float ContentRevealDelay = 0.0f;

    // --- 진입 순간 캐릭터 위치를 중심으로 한 그리드 확산의 최종 반경(cm).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Entry|Wave",
        meta=(ClampMin="1", Units="cm"))
    float EntryWaveRadiusWorld = 10000.0f;

    // --- BP가 내용의 표시·입력 상태를 정한다. C++은 위젯 트리와 레이아웃을 변경하지 않는다.
    UFUNCTION(BlueprintImplementableEvent, Category="Inventory|Entry")
    void OnInventoryEntryStarted();

    // --- 배경 채움 완료. BP에서 내용 표시나 추가 위젯 애니메이션을 실행한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Inventory|Entry")
    void OnInventoryEntryFinished();

protected:
    // --- Designer가 구성한 플레이어 패널. 다른 인벤토리 화면에서는 생략할 수 있다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UTerInventoryPlayerWidget> PlayerPanel;

    virtual void NativeOnActivated() override;
    virtual void NativeOnDeactivated() override;
    virtual void NativeDestruct() override;

    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual bool NativeOnHandleBackAction() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry,
        const FKeyEvent& Event) override;
private:
    friend class ATerPlayerController;
    friend class UTerInventoryPlayerWidget;
    friend class UTerTutorialComponent;
    friend class TerInventoryScreenPrivate::FMenuInputProcessor;

    // --- 입력과 진입 연출 수명 -----------------------------
    void RegisterMenuInput();
    void UnregisterMenuInput();
    bool HandleModuleNavigationKey(const ULocalPlayer& LocalPlayer, const FKeyEvent& Event);
    bool BeginInventoryEntry();
    void FinishInventoryEntry();
    void ReleaseInventoryEntry();
    void StartPlayerPresentation();
    void BindTutorialInventoryEntry();
    void ApplyPendingInventoryEntrySlot();
    bool IsTutorialInventoryEntryPending() const;
    void WaitForTutorialInventoryCamera(FGameplayTag ProfileTag);
    void ReportTutorialInventoryEntry(bool bEntered);
    void ClearTutorialInventoryEntry();
    void ReleaseInventoryCamera();
    // --- 화면이 소유한 입력·카메라 상태 -----------------------------
    TSharedPtr<IInputProcessor> MenuInputProcessor;
    bool bModuleNavigationReady = false;
    TWeakObjectPtr<UTerCameraComponent> InventoryCamera;
    FTerCameraRequestHandle InventoryCameraRequest;
    TWeakObjectPtr<UTerCameraModifier_InventoryEntry> EntryModifier;
    FTimerHandle EntryTimer;
    TWeakObjectPtr<UTerTutorialComponent> InventoryEntryTutorial;
    FGuid TutorialInventoryEntryRunId;
    FGameplayTag TutorialInventoryCameraProfile;
};
