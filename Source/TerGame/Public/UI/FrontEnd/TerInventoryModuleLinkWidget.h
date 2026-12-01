#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "UI/Foundation/TerUIEffectTypes.h"
#include "TerInventoryModuleLinkWidget.generated.h"

class UButton;
class UCurveFloat;
class UImage;
class USceneComponent;
class USizeBox;
class UTerInventoryModuleLinkWidget;

// --- 화면 페이즈의 식별자. 장착 슬롯이나 실제 모듈 데이터를 대체하지 않는다.
UENUM(BlueprintType)
enum class ETerInventoryModulePhase : uint8
{
    Character,
    Weapon,
    Suget,
    None UMETA(DisplayName="Overview (No Selection)"),
    Burst,
    // --- 외형 화면 탭(2026-11-25). 캐릭터 페이즈처럼 엘리 부위 소켓을 쓰고, 칸 목록만 외형 칸이다.
    AppearanceSkeletal UMETA(DisplayName="Appearance Skeletal"),
    AppearanceStatic UMETA(DisplayName="Appearance Static")
};

// --- 엘리 몸 부위 소켓을 쓰는 페이즈(캐릭터 모듈과 외형 탭). 카메라·라벨·대상 소켓을 같은 규칙으로 처리한다.
inline bool IsTerInventoryCharacterLikePhase(ETerInventoryModulePhase Phase)
{
    return Phase == ETerInventoryModulePhase::Character || Phase == ETerInventoryModulePhase::AppearanceSkeletal
        || Phase == ETerInventoryModulePhase::AppearanceStatic;
}

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerInventoryModulePhaseRequested,
    ETerInventoryModulePhase, Phase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerInventoryModuleLinkHovered,
    UTerInventoryModuleLinkWidget*, Link, bool, bHovered);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerInventoryModuleLinkClicked,
    UTerInventoryModuleLinkWidget*, Link);

// --- 모듈 링크의 도킹 표시 상태. Progress는 Preview 자리(0)에서 OverviewTarget(1)까지의 보간 비율이다.
USTRUCT(BlueprintType)
struct FTerInventoryModuleDockFrame
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Dock")
    float Progress = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category="Dock")
    float Opacity = 1.0f;

    UPROPERTY(BlueprintReadOnly, Category="Dock")
    ESlateVisibility Visibility = ESlateVisibility::SelfHitTestInvisible;

    UPROPERTY(BlueprintReadOnly, Category="Dock")
    bool bDecorationsVisible = true;
};

// --- BP가 배치한 아이콘에 리드라인과 시계방향 코너스캔을 그린다. 크기는 IconSize, 도킹 이동은 렌더 트랜스폼으로 처리한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryModuleLinkWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UTerInventoryModuleLinkWidget(const FObjectInitializer& ObjectInitializer);

    // --- 클릭 시 요청할 페이즈. 자동 대상 연결도 이 값을 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module Link|Target")
    ETerInventoryModulePhase Phase = ETerInventoryModulePhase::Character;

    // --- 무기 페이즈에서 추적할 실제 장비 표시 슬롯.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Target",
        meta=(EditCondition="Phase == ETerInventoryModulePhase::Weapon", EditConditionHides))
    FTerEquipmentSlot WeaponSlot = TerEquipmentSlots::Katana;

    // --- 시작점의 메시 소켓/본. None은 컴포넌트 위치이며 없는 소켓이면 선만 숨긴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Target")
    FName TargetSocket;

    // --- 소켓/컴포넌트 로컬 공간의 시작점 보정(cm). 대상의 회전·이동을 따라간다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Target", meta=(Units="cm"))
    FVector TargetOffset = FVector::ZeroVector;

    // --- 소유 플레이어의 몸체/장착무기/스겟을 읽는다. 끄면 Set Leader Target으로 공급한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Target")
    bool bResolveOwnerTarget = true;

    // --- 아이콘 영역 크기(Slate 단위). 0인 축은 내용 크기를 따른다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module Link|Layout")
    FVector2D IconSize = FVector2D(72.0f, 80.0f);

    // --- 모듈을 선택했을 때 이 아이콘이 위치·크기를 맞출 Overview 아이콘 위젯 이름. 대상은 투명한 자리로만 쓰인다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module Link|Module", meta=(GetOptions="GetLayoutWidgetNames"))
    FName OverviewTarget;

    // --- 호버·선택 시 열 소켓 목록 위젯 이름. 비우면 해칭만 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module Link|Module", meta=(GetOptions="GetLayoutWidgetNames"))
    FName SocketList;

    // --- 목록 엔트리 수. -1은 전체, 0은 목록 없이 해칭만 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module Link|Module", meta=(ClampMin="-1"))
    int32 ListEntryCount = -1;

    // --- 외부 표시 대상 연결. 게임플레이 객체를 변경하지 않으며 약한 참조만 보관한다.
    UFUNCTION(BlueprintCallable, Category="Module Link|Target")
    void SetLeaderTarget(USceneComponent* Component);

    // --- 실제 페이즈 선택은 호스트 BP의 공통 선택 함수로 전달한다.
    UPROPERTY(BlueprintAssignable, Category="Module Link|Selection")
    FTerInventoryModulePhaseRequested OnPhaseRequested;

    UPROPERTY(BlueprintAssignable, Category="Module Link|Selection")
    FTerInventoryModuleLinkHovered OnLinkHovered;

    UPROPERTY(BlueprintAssignable, Category="Module Link|Selection")
    FTerInventoryModuleLinkClicked OnLinkClicked;

    // --- 같은 선택 상태를 다시 적용해도 연출을 재시작하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Module Link|Selection")
    void SetSelected(bool bSelected);

    // --- 전신샷 탐색은 링크의 실제 버튼을 사용한다. 외부 컨테이너에는 포커스를 주지 않는다.
    UWidget* GetNavigationFocusTarget() const;

    // --- 전신샷에서 방향키로 고른 링크의 해칭을 표시한다.
    void SetNavigationHighlighted(bool bHighlighted);

    // --- 선택 또는 호버의 해칭 표시를 BP로 알린다. 클릭 가능 여부는 선택 상태로 결정한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Module Link|Selection")
    void OnSelectionChanged(bool bIsSelected);

    // --- true이면 생성·확장은 완료 상태로 두고 기존 아이콘 딜레이 후 세 요소를 함께 블링크한다.
    UFUNCTION(BlueprintCallable, Category="Module Link|Animation")
    void ReplayReveal(bool bBlinkOnly = false);

    // --- 선·코너 표시를 전환한다. 다시 표시하면 대기 후 재생하며 아이콘은 유지한다.
    UFUNCTION(BlueprintCallable, Category="Module Link|Dock")
    void SetDecorationsVisible(bool bVisible);

    // --- 최초 진입 시 리드라인·코너·아이콘 연출 전 대기(초). 전신샷 복귀에는 적용하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Animation|Timing",
        meta=(ClampMin="0.0", Units="s"))
    float RevealStartDelay = 0.2f;

    // --- 뎁스 복귀 시 선·코너 재생성 전 대기(초). 아이콘 표시에는 영향을 주지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Animation|Timing",
        meta=(ClampMin="0.0", Units="s"))
    float DecorationReplayDelay = 0.15f;

    // --- 아이콘·코너의 BP 렌더 위치 보정(Slate 단위). X+는 오른쪽, Y+는 아래며 선 끝점도 따라간다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Layout")
    FVector2D IconAndCornerOffset = FVector2D::ZeroVector;

    // --- 대상부터 아이콘 왼쪽 중앙까지 리드라인이 생성되는 시간(초). 0은 즉시 완성.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Leader",
        meta=(ClampMin="0.0", Units="s"))
    float LeaderDuration = 0.3f;

    // --- 정규화 시간 0~1에 대한 리드라인 길이 0~1. None은 선형이며 완료 시 길이 1로 고정한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Leader")
    TObjectPtr<UCurveFloat> LeaderGrowthCurve;

    // --- 끝점 앞 수평 구간 길이(Slate 단위). 0이면 대상부터 직선으로 연결한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Leader",
        meta=(ClampMin="0.0"))
    float LeaderElbowLength = 70.0f;

    // --- 리드라인 두께(Slate 단위). 0이면 선만 숨긴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Leader",
        meta=(ClampMin="0.0"))
    float LeaderThickness = 1.5f;

    // --- 리드라인 완료 후 코너스캔(점 생성)이 시작되기까지의 대기(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Corner Scan",
        meta=(ClampMin="0.0", Units="s"))
    float CornerDelay = 0.04f;

    // --- 타겟 인포와 같은 생성 연출(점 → ㄱ자 확장 → 내부 점 점멸·소멸). 완료 후 ㄱ자는 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Corner Scan")
    FTerUICornerScanSettings CornerScan;

    // --- 코너스캔 선 두께(px). 1 미만은 불투명도로 표현한다. 0이면 코너스캔 전체를 숨긴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Corner Scan",
        meta=(ClampMin="0.0"))
    float CornerThickness = 1.5f;

    // --- BP 버튼 바깥으로 코너를 확장하는 여백(Slate 단위).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Corner Scan",
        meta=(ClampMin="0.0"))
    float CornerPadding = 8.0f;

    // --- 최초 진입 시 Reveal Start Delay 이후 아이콘 블링크까지의 대기(초). 복귀 딜레이와 독립적이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Icon Reveal",
        meta=(ClampMin="0.0", Units="s"))
    float IconDelay = 0.0f;

    // --- 선택 아이콘의 복귀 이동 완료부터 전체 링크 블링크까지의 대기(초). 0이면 도착 즉시 시작한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Icon Reveal",
        meta=(ClampMin="0.0", Units="s"))
    float ReturnIconDelay = 0.0f;

    // --- 아이콘 블링크의 전체 길이(초). 0이면 대기 후 즉시 표시하고 완료 시 불투명도 1을 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Icon Reveal",
        meta=(ClampMin="0.0", Units="s"))
    float IconBlinkDuration = 0.4f;

    // --- 정규화 시간 0~1에 대한 아이콘 불투명도 0~1. None은 지정 횟수의 켜짐/꺼짐을 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Icon Reveal")
    TObjectPtr<UCurveFloat> IconBlinkCurve;

    // --- 커브를 지정하지 않았을 때의 블링크 횟수. 커브 사용 시 이 속성은 숨긴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Icon Reveal",
        meta=(ClampMin="1", UIMax="10", EditCondition="IconBlinkCurve == nullptr", EditConditionHides))
    int32 IconBlinkCount = 3;

    // --- 미선택 상태의 리드라인/코너 색과 불투명도.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Color")
    FLinearColor InactiveColor = FLinearColor(0.8f, 0.9f, 1.0f, 0.7f);

    // --- 선택된 페이즈의 리드라인/코너 색과 불투명도.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Module Link|Appearance|Color")
    FLinearColor SelectedColor = FLinearColor(1.0f, 0.72f, 0.3f, 1.0f);

protected:
    virtual void NativePreConstruct() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
        const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
        const FWidgetStyle& Style, bool bParentEnabled) const override;

    // --- Designer의 실제 클릭 영역. 이 버튼의 위치·크기로 선 끝점과 코너 영역을 계산한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UButton> PhaseButton;

    // --- BP의 아이콘 Image. C++은 생성 연출의 불투명도만 갱신하며 브러시·배치를 변경하지 않는다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
    TObjectPtr<UImage> PhaseIcon;

    // --- IconSize를 적용하는 아이콘 영역. 클릭 영역(PhaseButton)을 감싼다.
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<USizeBox> IconSizeBox;

private:
    UFUNCTION()
    TArray<FString> GetLayoutWidgetNames() const;

    UFUNCTION()
    void HandlePhaseClicked();

    UFUNCTION()
    void HandlePhaseHovered();

    UFUNCTION()
    void HandlePhaseUnhovered();

    USceneComponent* ResolveTarget() const;
    bool ProjectTarget(FVector2D& AbsolutePosition) const;
    float GetRevealDuration() const;
    float GetIconRevealDelay() const;
    float GetDecorationDuration() const;
    float GetIconOpacity(float AnimationTime) const;
    void UpdateIconReveal();

    TWeakObjectPtr<USceneComponent> LeaderTarget;
    FVector2D LeaderAbsolutePosition = FVector2D::ZeroVector;
    float RevealElapsed = 0.0f;
    float DecorationElapsed = 0.0f;
    bool bBlinkOnlyReveal = false;
    bool bHasProjectedTarget = false;
    bool bSelected = false;
    bool bIconHovered = false;
    bool bNavigationHighlighted = false;
    bool bDecorationsVisible = true;
    // --- Paint의 최대 3점 버퍼는 위젯이 소유하고 매 프레임 재사용한다.
    mutable TArray<FVector2D> DrawPoints;
};
