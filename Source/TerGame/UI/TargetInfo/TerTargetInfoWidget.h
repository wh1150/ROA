#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "UI/TerUIUserWidget.h"
#include "Styling/SlateBrush.h"
#include "UI/Foundation/TerUIEffectTypes.h"
#include "TerTargetInfoWidget.generated.h"

class UTerTargetInfoViewModel;
class UTerTargetInfoProfile;
class UTerTargetInfoProfileComponent;
struct FTerTargetInfoScanSequence;
class USkeletalMeshComponent;
class UTerArmorInfoWidget;
class UProgressBar;
class UTextBlock;
class UImage;
class UMeshComponent;
class UTerTargetCornerScanWidget;
class UInputAction;
class UEnhancedInputComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
struct FStreamableHandle;
class UCurveFloat;
class FSlateTextLayout;
struct FTerLockOnTargetChangedMessage;
struct FTerBossEncounterMessage;

namespace TerTargetArmorLayout
{
    // 두 선분이 서로 내부에서 교차하면 true. 아머 리드라인 교차 검사용.
    bool SegmentsIntersect(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D);
}

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerLockOnEntryFinished, AActor*, Target);

UENUM(BlueprintType)
enum class ETerTargetInfoKind : uint8
{
    WholeTarget,
    Armor
};

UENUM(BlueprintType)
enum class ETerInfoLinePlacement : uint8
{
    AboveLine UMETA(DisplayName = "Widget Above Line"),
    BelowLine UMETA(DisplayName = "Widget Below Line")
};

UENUM(BlueprintType)
enum class ETerLeaderAngleMode : uint8
{
    ScreenDiagonal UMETA(DisplayName = "Screen Diagonal (Legacy)"),
    InfoToMarkerDirection UMETA(DisplayName = "Target Center To Armor Marker")
};

UENUM(BlueprintType)
enum class ETerTargetHealthPlacement : uint8
{
    LeaderLine UMETA(DisplayName = "Leader Line"),
    ScreenTopCenter UMETA(DisplayName = "Screen Top Center"),
    AboveTarget UMETA(DisplayName = "Above Target")
};

UENUM(BlueprintType)
enum class ETerArmorInfoEndMode : uint8
{
    StayOnLeader UMETA(DisplayName = "Stay On Leader"),
    DockBelowHealth UMETA(DisplayName = "Dock Below Health")
};

UENUM(BlueprintType)
enum class ETerTargetInfoDisplayMode : uint8
{
    LeaderLine,
    MarkerBox
};

UENUM(BlueprintType)
enum class ETerTargetLeaderStartMode : uint8
{
    Detached,
    AttachedThenDetach
};

// --- 완성된 모서리 점멸 → 렌더박스 도착 → 내부 점 생성·이동·점멸 → 시계방향 소멸.
USTRUCT(BlueprintType)
struct TERGAME_API FTerTargetCornerScanSettings
{
    GENERATED_BODY()

    // --- 내부/외부 점의 한 변 길이(px).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Inner Dot Appearance",
        meta = (ClampMin = "0"))
    float DotSize = 3.0f;

    // --- 내부 마름모의 최초 반경 비율. 1은 외부 사각형 변 중앙, 1 초과는 상자 바깥이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Inner Dot Appearance",
        meta = (ClampMin = "0"))
    float InnerStartRatio = 0.25f;

    // --- 내부 점의 도착 반경 비율. 1은 테두리, 1.2는 중심 기준 반경의 120% 위치다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Inner Dot Appearance",
        meta = (ClampMin = "0"))
    float InnerEndRatio = 1.0f;

    // --- 코너가 도착한 후 내부 점이 시작 위치에서 생성되는 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Inner Dot Animation",
        meta = (ClampMin = "0", DisplayName = "Inner Dot Create Duration", Units = "s"))
    float DotDuration = 0.04f;

    // --- 최초 점 생성의 불투명도. X=Dot Duration의 시간 0~1, Y=불투명도 0~1.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Inner Dot Animation")
    TObjectPtr<UCurveFloat> DotOpacityCurve;

    // --- 내부 점 이동 시간(초). 외부 코너 이동 시간과 독립적으로 조절한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Inner Dot Animation",
        meta = (ClampMin = "0"))
    float InnerExpandDuration = 0.15f;

    // --- 내부 마름모 점의 확장 진행률. X=확장 시간 0~1, Y=진행률 0~1. 미지정 시 기본 감속.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Inner Dot Animation")
    TObjectPtr<UCurveFloat> InnerExpansionCurve;

    // --- 도착한 내부 점이 깜빡이는 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Inner Dot Animation",
        meta = (ClampMin = "0"))
    float InnerBlinkDuration = 0.12f;

    // --- 구형 공통 연출 호환값. 타겟 코너스캔은 Inner Blink Duration 동안 3회 점멸한다.
    UPROPERTY(BlueprintReadWrite, Category = "Corner Scan|Inner Dot Animation")
    float BlinkInterval = 0.06f;

    // --- 구형 연출 호환값. 현재 내부 점은 공통 함수로 3회 점멸한다.
    UPROPERTY(BlueprintReadWrite, Category = "Corner Scan|Inner Dot Animation")
    TObjectPtr<UCurveFloat> InnerBlinkCurve;

    // --- 내부 점이 사라지는 시간(초). 완료 후 스캔 정보가 표시된다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Inner Dot Animation",
        meta = (ClampMin = "0"))
    float InnerFadeDuration = 0.08f;

    // --- 내부 점 소멸 진행률. X=페이드 시간 0~1, Y=소멸률 0~1. 불투명도는 1-Y.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Inner Dot Animation")
    TObjectPtr<UCurveFloat> InnerFadeCurve;

    // --- 외부 ㄱ자 각 변의 길이(px). 작은 상자에서는 반변 이하로 제한한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Appearance",
        meta = (ClampMin = "0"))
    float CornerLength = 14.0f;

    // --- 렌더박스 중심 기준 시작 배율. 1은 원래 위치, 1.2는 120%. 선 길이는 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Appearance",
        meta = (ClampMin = "0"))
    float StartScale = 1.2f;

    // --- 렌더박스 중심 기준 종료 배율. 1은 렌더박스 원래 크기이며 선 길이는 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Appearance",
        meta = (ClampMin = "0"))
    float EndScale = 1.0f;

    // --- 스케일 보간 커브. X=이동 시간 0~1, Y=진행률 0~1. None은 기본 감속.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Appearance",
        meta = (DisplayName = "Scale Curve"))
    TObjectPtr<UCurveFloat> GrowthCurve;

    // --- 시작 회전(도). 렌더박스 중심 기준이며 종료 회전까지 숫자 그대로 보간한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Appearance",
        meta = (Units = "deg"))
    float StartRotation = 0.0f;

    // --- 종료 회전(도). 0은 원래 방향이며 360을 지정하면 한 바퀴 회전한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Appearance",
        meta = (Units = "deg"))
    float EndRotation = 0.0f;

    // --- 회전 보간 커브. X=이동 시간 0~1, Y=진행률 0~1. None은 기본 감속.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Appearance")
    TObjectPtr<UCurveFloat> RotationCurve;

    // --- 완성된 코너가 시작 위치에서 3회 점멸하는 시간(초). 완료 후 알파는 1이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Animation",
        meta = (ClampMin = "0", Units = "s"))
    float CornerBlinkDuration = 0.3f;

    // --- 3회 점멸 완료 후 렌더박스로 이동하기 전 대기 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Animation",
        meta = (ClampMin = "0", Units = "s"))
    float CornerMoveDelay = 0.1f;

    // --- 외부 ㄱ자가 시작 배율·회전에서 종료 배율·회전까지 이동하는 공통 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Animation",
        meta = (ClampMin = "0.01", DisplayName = "Corner Move Duration", Units = "s"))
    float GrowDuration = 0.25f;

    // --- 내부 점 소멸과 외부 생성이 모두 끝난 뒤 외부 ㄱ자 유지 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Animation",
        meta = (ClampMin = "0"))
    float HoldDuration = 1.0f;

    // --- 각 ㄱ자가 시계방향으로 이동하며 짧아지는 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Animation",
        meta = (ClampMin = "0.01"))
    float EraseDuration = 0.2f;

    // --- 각 ㄱ자의 시계방향 소멸 진행률. X=각 모서리의 소멸 시간 0~1, Y=진행률 0~1.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Animation")
    TObjectPtr<UCurveFloat> EraseCurve;

    // --- 네 ㄱ자의 소멸 시작 시간차 범위(초). 각 모서리는 서로 다른 시점에 소멸한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Corner Animation",
        meta = (ClampMin = "0"))
    float EraseStagger = 0.08f;

    // --- 장갑 시작 사이의 랜덤 간격 최소/최대(초). 외부 ㄱ자 완성부터 누적한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan")
    FVector2D ArmorInterval = FVector2D(0.05, 0.15);

    // --- 소멸 중 리드라인 연결점의 중앙 수렴률. X=전체 소멸 시간 0~1, Y=수렴률 0~1.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan")
    TObjectPtr<UCurveFloat> LeaderConvergeCurve;

    // --- 스캔 정보 각 줄의 소멸률. X=해당 줄의 소멸 시간 0~1, Y=소멸률 0~1.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan")
    TObjectPtr<UCurveFloat> ScanInfoFadeCurve;

    // --- 생성 연출 값만 공통 코너스캔 설정으로 복사한다. 저장된 BP 값의 구조는 그대로 둔다.
    float GetCornerArrivalTime() const;
    void EvaluateCornerTransform(float Elapsed, float& OutScale, float& OutRotation) const;
};

// --- 전체 타겟과 장갑에 독립적으로 적용할 표시 조합.
USTRUCT(BlueprintType)
struct TERGAME_API FTerTargetInfoPresentation
{
    GENERATED_BODY()

    // --- 리드라인으로 분리하거나 마크 상자 좌상단에 계속 부착한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presentation")
    ETerTargetInfoDisplayMode DisplayMode = ETerTargetInfoDisplayMode::LeaderLine;

    // --- 리드라인 시작 위치. 내부 점 도착 시 부착된 패널을 리드라인으로 분리한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presentation",
        meta = (EditCondition = "DisplayMode == ETerTargetInfoDisplayMode::LeaderLine"))
    ETerTargetLeaderStartMode LeaderStart = ETerTargetLeaderStartMode::Detached;

    // --- 좌상단 부착 정보 박스의 보더 표시 여부. 끄면 내용과 내부 패딩은 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presentation|Info Border")
    bool bShowAttachedBorder = true;

    // --- 마크 박스에 부착된 정보 패널의 테두리 두께(px). 머리 위/화면 고정에는 적용하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presentation|Info Border",
        meta = (ClampMin = "0.1", EditCondition = "bShowAttachedBorder"))
    float AttachedBorderThickness = 1.0f;

    // --- 보더 안쪽과 내용 사이 패딩(px). 값을 바꿔도 보더는 마크 박스 좌상단 선에 붙어 있다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presentation|Info Border",
        meta = (ClampMin = "0", DisplayName = "Inner Padding"))
    float AttachedBorderPadding = 4.0f;

    // --- 리드라인으로 분리될 때 테두리가 두 번 깜빡이며 사라지는 시간(초). 0이면 즉시 제거한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presentation|Info Border",
        meta = (ClampMin = "0", Units = "s", EditCondition = "bShowAttachedBorder"))
    float AttachedBorderFadeDuration = 0.2f;

};

UENUM(BlueprintType)
enum class ETerTargetMarkerPhase : uint8
{
    None,
    Dot,
    RoundedSquare,
    Hold,
    Shrink,
    Settled
};

// --- 타겟·아머 표시 위젯. 대상 선택과 카메라 제어는 락온 시스템이 담당한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerTargetInfoWidget : public UTerUIUserWidget
{
    GENERATED_BODY()

public:
    UTerTargetInfoWidget(const FObjectInitializer& ObjectInitializer);

    // --- Designer에서 구성한 HUD 루트를 표시한다. 별도 효과 호스트를 자동 생성하지 않는다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|HUD")
    bool AddHUDToPlayerScreen(int32 ZOrder = 0);

    // --- 루트 BP가 배치할 레이어 태그. 장갑은 전체 타겟의 태그를 공유한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|HUD")
    FGameplayTag HUDLayerTag;

    // --- BP로 구성한 외부 HUD와 내용 위젯의 수명을 함께 관리한다.
    void SetHUDRoot(UUserWidget* Root) { HUDRoot = Root; }

    virtual void RemoveFromParent() override;

    // --- BP 설정 / 카테고리별 속성

    // --- Corner Scan의 단계별 시간과 장갑 비동기 시작 간격.
    UPROPERTY(BlueprintReadOnly, Category = "Target Info|Appearance")
    FTerTargetCornerScanSettings CornerScan;

    // --- 플레이어 메시 바운드와의 회피 간격(px).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Avoidance",
        meta = (ClampMin = "0",
            DisplayName = "Player Bounds Gap",
            ToolTip = "플레이어 메시 바운드와의 회피 간격(px)."))
    float PlayerBoundsGap = 4.0f;

    // --- 등록 위젯 및 다른 정보 패널과의 회피 간격(px).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Avoidance",
        meta = (ClampMin = "0",
            DisplayName = "Widget Gap",
            ToolTip = "등록 위젯 및 다른 정보 패널과의 회피 간격(px)."))
    float WidgetGap = 8.0f;

    // --- 아머의 일반 배치 실패 시 허용할 겹침(px). 각 축은 패널 크기의 25% 이내로 제한한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Armor|Placement",
        meta = (ClampMin = "0"))
    float ArmorPlacementOverlapTolerance = 48.0f;

    // --- 아머의 일반 배치 실패 시 화면 밖 허용 여유(px). 패널의 최소 75%는 화면 안에 둔다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Armor|Placement",
        meta = (ClampMin = "0"))
    float ArmorPlacementEdgeTolerance = 64.0f;

    // --- 중심 기준 가로·세로 비율. 이 영역과 겹치면 대기 없이 보간 회피합니다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Avoidance",
        meta = (ClampMin = "0", ClampMax = "1", DisplayName = "Immediate Avoidance Ratio",
            ToolTip = "중심 기준 가로·세로 비율. 이 영역과 겹치면 대기 없이 보간 회피합니다."))
    float ImmediateAvoidanceRatio = 0.8f;

    // --- 지연 영역의 중심 기준 크기 비율. 원래 바운드보다 작아지지 않습니다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Avoidance",
        meta = (ClampMin = "1", DisplayName = "Delayed Avoidance Ratio",
            ToolTip = "지연 영역의 중심 기준 크기 비율. 원래 바운드보다 작아지지 않습니다."))
    float DelayedAvoidanceRatio = 1.0f;

    // --- 바깥 영역에 연속 진입한 뒤 회피할 시간. 벗어나면 초기화됩니다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Avoidance",
        meta = (ClampMin = "0", Units = "s", DisplayName = "Avoidance Delay",
            ToolTip = "바깥 영역에 연속 진입한 뒤 회피할 시간. 벗어나면 초기화됩니다."))
    float AvoidanceDelay = 1.0f;

    // --- 최대 수평 거리(px). 초과분만 이동합니다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Layout",
        meta = (ClampMin = "0",
            DisplayName = "Maximum Follow Distance",
            ToolTip = "최대 수평 거리(px). 초과분만 이동합니다."))
    float InfoFollowDistance = 200.0f;

    // --- 패널 이동의 보간 속도. 리드라인·적 머리 위·화면 중앙 상단 배치에 적용한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Layout",
        meta = (ClampMin = "0.1",
            DisplayName = "Movement Interpolation Speed",
            ToolTip = "리드라인·적 머리 위·화면 중앙 상단 이동의 보간 속도. 높을수록 빠릅니다. 최소 0.1."))
    float InfoFollowSpeed = 10.0f;

    // --- 일반 패널 배치를 제외할 화면 상단 비율. 중앙 대체 HUD는 예외입니다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Layout",
        meta = (ClampMin = "0", ClampMax = "0.45",
            DisplayName = "Top Excluded Ratio",
            ToolTip = "일반 패널 배치를 제외할 화면 상단 비율. 중앙 대체 HUD는 예외입니다."))
    float TopExcludedRatio = 0.25f;

    // --- 일반 패널 배치를 제외할 화면 하단 비율입니다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Layout",
        meta = (ClampMin = "0", ClampMax = "0.45",
            DisplayName = "Bottom Excluded Ratio",
            ToolTip = "일반 패널 배치를 제외할 화면 하단 비율입니다."))
    float BottomExcludedRatio = 0.25f;

    // --- 몬스터 및 등록 Actor 바운드와의 회피 간격(px).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Layout",
        meta = (ClampMin = "0",
            DisplayName = "Monster Bounds Gap",
            ToolTip = "몬스터 및 등록 Actor 바운드와의 간격(px). 기존 InfoGap 값입니다."))
    float InfoGap = 24.0f;

    // --- 리드라인 및 락온 해제 시 HUD 숨김 블링크 시간(초).
    UPROPERTY(BlueprintReadWrite,
        Category = "Target Info|Appearance|Leader",
        meta = (ClampMin = "0",
            Units = "s",
            DisplayName = "Leader Blink Duration",
            ToolTip = "리드라인 표시/숨김 및 락온 해제 시 HUD 블링크 시간(초)."))
    float LeaderBlinkDuration = 0.3f;

    // --- 리드라인 연결점 보간 속도. 좌우 모서리와 상하 연결 변경에 적용합니다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Leader",
        meta = (ClampMin = "0.1", DisplayName = "Leader Connection Interp Speed",
            ToolTip = "리드라인 연결점 보간 속도. 좌우 모서리와 상하 연결 변경에 적용합니다."))
    float LeaderConnectionInterpSpeed = 12.0f;

    // --- 락온/Tab 표시·숨김 시 장갑별 무작위 시간차의 최댓값(초). 0이면 동시 전환합니다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Leader",
        meta = (ClampMin = "0", Units = "s", DisplayName = "Toggle Blink Timing Variation",
            ToolTip = "락온/Tab 표시·숨김 시 장갑별 무작위 시간차의 최댓값(초). 0이면 동시 전환합니다."))
    float ToggleBlinkTimingVariation = 0.06f;

    // --- 이 WBP 인스턴스 전용 마커 머티리얼. 다른 WBP에서 복사하지 않는다.
    UPROPERTY(BlueprintReadOnly, Category = "Target Info|Appearance|Materials",
        meta = (DisplayName = "Marker Material"))
    TObjectPtr<UMaterialInterface> MarkerMaterial;

    // --- 이 WBP 전용 리드라인 머티리얼입니다.
    UPROPERTY(BlueprintReadOnly, Category = "Target Info|Appearance|Materials",
        meta = (DisplayName = "Leader Material", ToolTip = "이 WBP 전용 리드라인 머티리얼입니다."))
    TObjectPtr<UMaterialInterface> LeaderMaterial;

    // --- 코너스캔 내부 배경에 사용할 UI 머티리얼/인스턴스. 지정 시 전용 마커 위젯의 배경을 덮어쓴다.
    UPROPERTY(BlueprintReadWrite, BlueprintSetter = SetBackgroundMaterial,
        Category = "Target Info|Appearance|Materials",
        meta = (DisplayName = "Background Material"))
    TObjectPtr<UMaterialInterface> BackgroundMaterial;

    // --- 코너스캔 배경을 안쪽으로 줄일 좌/상/우/하 여백(px). 코너와 점에는 적용하지 않는다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Materials",
        meta = (DisplayName = "Background Padding", ClampMin = "0"))
    FMargin BackgroundPadding = FMargin(0.0f);

    // --- 최초 패널 연결 가장자리의 선 그리기 시간(초). 리드라인 블링크 후 시작합니다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Panel Reveal",
        meta = (ClampMin = "0",
            Units = "s",
            DisplayName = "Info Edge Line Duration",
            ToolTip = "최초 패널 연결 가장자리의 선 그리기 시간(초). 리드라인 블링크 후 시작합니다."))
    float InfoLineDuration = 0.08f;

    // --- 최초 패널이 연결 가장자리에서 위/아래로 확장되는 시간(초).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Panel Reveal",
        meta = (ClampMin = "0",
            Units = "s",
            DisplayName = "Info Box Expand Duration",
            ToolTip = "최초 패널이 연결 가장자리에서 위/아래로 확장되는 시간(초)."))
    float InfoBoxDuration = 0.08f;

    // --- 최초 이름과 체력 내용의 블링크 시간(초).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Panel Reveal",
        meta = (ClampMin = "0",
            Units = "s",
            DisplayName = "Info Content Blink Duration",
            ToolTip = "최초 이름과 체력 내용의 블링크 시간(초)."))
    float InfoBlinkDuration = 0.13f;

    // --- 리드라인이 없을 때 패널 가장자리 선에 사용할 색상. 마커/리드라인 색은 머티리얼에서 설정합니다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Style",
        meta = (DisplayName = "Fallback Panel Line Color",
            ToolTip = "리드라인이 없을 때 패널 가장자리 선에 사용할 색상. 마커/리드라인 색은 머티리얼에서 설정합니다."))
    FLinearColor MarkerColor = FLinearColor(0.1f, 0.8f, 1.0f);

    // --- 코너 마커 두께(px). 리드라인 두께와 독립적으로 조절한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Style",
        meta = (ClampMin = "0.01", UIMin = "0.01", DisplayName = "Corner Line Thickness",
            ToolTip = "코너 마커 두께(px). 최소 0.01. 1 미만은 픽셀 커버리지를 줄여 얇게 표시합니다."))
    float MarkerThickness = 2.0f;

    // --- 리드라인 및 패널 연결선 두께(px). 코너 마커 두께에 영향을 주지 않는다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Style",
        meta = (ClampMin = "0.01", UIMin = "0.01", DisplayName = "Leader Line Thickness",
            ToolTip = "리드라인과 패널 연결선 두께(px). 최소 0.01. MID의 Thickness에 전달합니다."))
    float LeaderThickness = 1.0f;

    // --- 락온 시작 시 문자를 복호화하는 시간(초). 작을수록 빠르고 0이면 즉시 복원한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Text Reveal",
        meta = (ClampMin = "0", Units = "s", DisplayName = "Lock On Text Reveal Duration"))
    float TextRevealDuration = 0.6f;

    // --- 락온 타겟 변경 시 복호화하는 시간(초). 락온 시작 시간과 독립적으로 적용한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Text Reveal",
        meta = (ClampMin = "0", Units = "s"))
    float TargetChangeTextRevealDuration = 0.6f;

    // --- 스캔 정보만의 락온 시작 복호화 시간(초). 이름·HP·아머 복호화 시간과 독립적이다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Text Reveal",
        meta = (ClampMin = "0", Units = "s", EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ScanInfoTextRevealDuration = 0.6f;

    // --- 타겟 변경 시 스캔 정보만 복호화하는 시간(초). 0이면 즉시 복원한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Text Reveal",
        meta = (ClampMin = "0", Units = "s", EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ScanInfoTargetChangeTextRevealDuration = 0.6f;

    // --- 각 글자가 복원된 순간 두 번 깜빡이는 전체 시간(초). 0이면 점멸을 생략한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Text Reveal",
        meta = (ClampMin = "0", Units = "s"))
    float TextCompleteBlinkDuration = 0.16f;

    // --- 일반 정보 행의 시작 간격(초). 스캔 정보는 Scan Info > Appear의 랜덤 시작 간격을 쓴다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Text Reveal",
        meta = (ClampMin = "0", Units = "s"))
    float TextRowStartInterval = 0.2f;

    // --- 이름·HP·아머 이름의 각 글자가 생성될 때 깜빡이는 시간(초). 복호화와 동시에 진행한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Text Reveal",
        meta = (ClampMin = "0", Units = "s"))
    float TextAppearBlinkDuration = 0.12f;

    // --- 일반 정보 텍스트의 켜짐·꺼짐 주기(초). 스캔 정보와 같은 최소 주기 보정을 사용한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Text Reveal",
        meta = (ClampMin = "0.01", Units = "s"))
    float TextAppearBlinkInterval = 0.04f;

    // --- 글자별 생성 시작을 무작위로 늦출 최대 시간(초). 스캔 정보에도 적용하며 0이면 동시 시작한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Text Reveal",
        meta = (ClampMin = "0", Units = "s"))
    float TextAppearGlyphDelay = 0.08f;

    // --- BP: 무작위 문자를 교체할 주기. 최종 원문과 실시간 데이터는 별도로 갱신한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Text Reveal",
        meta = (ClampMin = "0.01", Units = "s"))
    float TextShuffleInterval = 0.035f;

    // --- BP: 복원 중 사용할 문자 목록. 비어 있으면 물음표를 사용한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Appearance|Text Reveal")
    FString TextScrambleCharacters = TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789%$^&#?");

    // --- 전체 적 이름·체력의 기본 배치. 상단 15%에서는 임시 고정하고 내려오면 이 값으로 복귀한다.
    UPROPERTY(BlueprintReadWrite, BlueprintSetter = SetHealthBarPlacement,
        Category = "Target Info|Target|Health",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    ETerTargetHealthPlacement HealthBarPlacement = ETerTargetHealthPlacement::LeaderLine;

    // --- 등급 태그별 최종 HP 배치. 태그가 없으면 기존 Health Bar Placement를 사용한다.
    UPROPERTY(BlueprintReadWrite, Category="Target Info|Target|Health|Rank")
    TMap<FGameplayTag, ETerTargetHealthPlacement> HealthPlacementByRank;

    // --- 보스 HP가 표시 중일 때 다른 적의 HP 배치. 기본은 코너스캔 박스 위다.
    UPROPERTY(BlueprintReadWrite, Category="Target Info|Target|Health|Rank")
    ETerTargetHealthPlacement OtherTargetPlacementDuringBoss = ETerTargetHealthPlacement::AboveTarget;

    // --- 화면 중앙 상단 및 상단 15% 진입 시 임시 고정 위치의 위쪽 여백(px).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Health",
        meta = (EditConditionHides, ClampMin = "0",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget"))
    float HealthBarTopMargin = 40.0f;

    // --- 이름·체력 패널의 표시 가능 영역에서 제외할 좌/상/우/하 화면 비율.
    // --- 패널이 이 영역 또는 렌더박스가 화면을 벗어나면 기존 중앙 상단으로 이동한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Health",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    FMargin HealthSafeAreaInsets = FMargin(0.0f, 0.15f, 0.0f, 0.0f);

    // --- 적 머리 위 모드에서 적 바운드 상단과 패널 사이 간격(px).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Health",
        meta = (EditConditionHides, ClampMin = "0",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget && (HealthBarPlacement == ETerTargetHealthPlacement::AboveTarget)"))
    float HealthBarHeadGap = 12.0f;

    // --- HP 바 생성 시 두 번 깜빡이는 전체 시간(초). 0이면 생성 점멸을 생략한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Health",
        meta = (ClampMin = "0", Units = "s", EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float HealthAppearBlinkDuration = 0.16f;

    // --- 전체 정보 위젯을 가로 리드라인 위/아래에 배치합니다. 위=하단 연결, 아래=상단 연결.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Layout",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides,
            DisplayName = "Target Widget Line Placement",
            ToolTip = "전체 정보 위젯을 가로 리드라인 위/아래에 배치합니다. 위=하단 연결, 아래=상단 연결."))
    ETerInfoLinePlacement TargetWidgetLinePlacement = ETerInfoLinePlacement::BelowLine;

    // --- 전체 타겟의 표시 방식·리드라인 시작·마커 종료 조합.
    UPROPERTY(BlueprintReadWrite, BlueprintSetter = SetTargetPresentation,
        Category = "Target Info|Target|Presentation",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    FTerTargetInfoPresentation TargetPresentation;

    // --- BP: 네모 오른쪽 가장자리와 임시 정보 사이의 간격. HUD 로컬 좌표 기준이다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info",
        meta = (ClampMin = "0", EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget",
            EditConditionHides))
    float MarkerInfoGap = 6.0f;

    // --- 이미지에 행별 생성·소멸 점멸을 적용한다. 끄면 패널이 숨겨질 때 함께 사라진다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Visuals",
        meta = (DisplayName = "Blink Images",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    bool bScanInfoBlinkImages = true;

    // --- 보더 배경에 행별 점멸을 적용한다. 자식 텍스트는 독립적으로 점멸한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Visuals",
        meta = (DisplayName = "Blink Borders",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    bool bScanInfoBlinkBorders = true;

    // --- 스캔 정보 한 줄의 생성 점멸 시간(초). 완료 후 계속 표시하며 문자 복원은 별도로 진행한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Appear",
        meta = (ClampMin = "0", Units = "s",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ScanInfoRowAppearDuration = 0.12f;

    // --- 줄별 생성 시작 간격(초). 표시마다 60~140%로 변주하며 앞줄 완료를 기다리지 않는다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Appear",
        meta = (ClampMin = "0", Units = "s",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ScanInfoRowAppearInterval = 0.035f;

    // --- 생성 중 켜짐·꺼짐 주기(초). 짧은 주기와 생성 시간보다 긴 주기는 소멸과 동일하게 보정한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Appear",
        meta = (ClampMin = "0.01", Units = "s",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ScanInfoAppearBlinkInterval = 0.04f;

    // --- 소멸 기준 시간. 재락온도 동일하며, 전체 시간 안에서 줄별 대기·점멸 구간을 배분한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Disappear",
        meta = (ClampMin = "0", Units = "s",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ScanInfoRowDisappearDuration = 0.12f;

    // --- 켜면 박스 축소 시간 이상 소멸한다. 재락온에도 적용하며 0초 즉시 소멸은 유지한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Disappear",
        meta = (DisplayName = "Match Marker Shrink Duration",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    bool bScanInfoMatchMarkerShrinkDuration = true;

    // --- 소멸 시간 예산의 기준 간격(초). 실제 행별 시간차는 Stagger Ratio로 배분한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Disappear",
        meta = (ClampMin = "0", Units = "s",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ScanInfoRowDisappearInterval = 0.035f;

    // --- 전체 소멸 시간 중 줄별 시작 시간차에 배분할 비율. 높여도 전체 길이는 늘지 않는다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Disappear",
        meta = (DisplayName = "Disappear Stagger Ratio", ClampMin = "0", ClampMax = "0.8",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ScanInfoDisappearStaggerRatio = 0.45f;

    // --- 소멸 시 켜짐·꺼짐 주기(초). 소멸 시간이 짧아도 이 주기의 두 번 점멸을 보장한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Disappear",
        meta = (ClampMin = "0.01", Units = "s",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ScanInfoDisappearBlinkInterval = 0.04f;

    // --- 소멸 점멸의 켜짐·꺼짐 경계를 부드럽게 할 비율. 0은 기존의 즉시 전환이다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Disappear",
        meta = (DisplayName = "Disappear Blink Softness", ClampMin = "0", ClampMax = "0.49",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ScanInfoDisappearBlinkSoftness = 0.2f;

    // --- 행 소멸 마지막에 밝기를 0으로 내릴 시간. 전체 길이 안에서 최대 25%만 사용한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Scan Info|Disappear",
        meta = (DisplayName = "Disappear End Fade Duration", ClampMin = "0", Units = "s",
            EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ScanInfoDisappearEndFadeDuration = 0.1f;

    // --- 체력 패널과 합류한 아머 목록 사이의 간격(px).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Armor Docking",
        meta = (ClampMin = "0", EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ArmorDockPanelGap = 8.0f;

    // --- 합류한 아머 행 사이의 간격(px).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Armor Docking",
        meta = (ClampMin = "0", EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float ArmorDockRowGap = 4.0f;

    // --- HP 패널 왼쪽 라인(X)과 선택 행 상단(Y) 기준 보정(px). 외형은 Designer에서 설정한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Armor Selection")
    FVector2D ArmorSelectionOffset = FVector2D::ZeroVector;

    // --- 합류한 아머를 선택하면 Ver 패널로 바꿔 리드라인 위치까지 이동하는 시간(초).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Armor|Selection Focus",
        meta = (ClampMin = "0", Units = "s", EditCondition = "InfoKind == ETerTargetInfoKind::Armor", EditConditionHides))
    float ArmorFocusMoveDuration = 0.25f;

    // --- 선택 아머 이동 커브. X=시간0~1, Y=진행률0~1. None이면 기본 감속을 사용한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Armor|Selection Focus",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::Armor", EditConditionHides))
    TObjectPtr<UCurveFloat> ArmorFocusMoveCurve;

    // --- 리드라인 위치 도착 후 코너·리드라인이 함께 3회 점멸하는 시간(초).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Armor|Selection Focus",
        meta = (ClampMin = "0", Units = "s", EditCondition = "InfoKind == ETerTargetInfoKind::Armor", EditConditionHides))
    float ArmorFocusBlinkDuration = 0.3f;

    // --- 타겟인포 프로필이 없는 경우의 아머 포커스 유지 시간(초).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Armor|Selection Focus",
        meta = (ClampMin = "0", Units = "s", EditCondition = "InfoKind == ETerTargetInfoKind::Armor", EditConditionHides))
    float ArmorFocusHoldDuration = 2.0f;

    // --- 선택바 최초 등장 시 공통 블링크 3회를 재생할 시간(초). 0이면 즉시 표시한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Armor Selection",
        meta = (ClampMin = "0", Units = "s"))
    float ArmorSelectionBlinkDuration = 0.4f;

    // --- 부위 변경 시 현재 표시 위치에서 새 행까지 이동하는 시간(초).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Armor Selection",
        meta = (ClampMin = "0", Units = "s"))
    float ArmorSelectionMoveDuration = 0.2f;

    // --- X=정규화 시간, Y=이동 진행도. 미지정 시 기본 감속을 사용한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Armor Selection")
    TObjectPtr<UCurveFloat> ArmorSelectionMoveCurve;

    // --- 목록 높이 외에 이름·체력 패널을 추가로 올릴 거리(px).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Armor Docking",
        meta = (ClampMin = "0", EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float HealthDockTopPadding = 12.0f;

    // --- 아머 목록 공간을 확보하며 이름·체력을 위로 이동하는 시간(초).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Armor Docking",
        meta = (ClampMin = "0", Units = "s", EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    float HealthDockMoveDuration = 0.35f;

    // --- 체력 패널 상승 커브. X=이동 시간 0~1, Y=진행률 0~1. 미지정 시 기본 감속.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Target|Armor Docking",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides))
    TObjectPtr<UCurveFloat> HealthDockMoveCurve;

    // --- 아머 정보를 리드라인에 유지하거나, 표시 후 체력바 아래 한 줄 목록으로 이동한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Armor|Docking",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::Armor", EditConditionHides))
    ETerArmorInfoEndMode ArmorEndMode = ETerArmorInfoEndMode::StayOnLeader;

    // --- 리드라인과 정보 내용이 표시된 뒤 합류 전까지 유지하는 시간(초).
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Armor|Docking",
        meta = (ClampMin = "0", Units = "s", EditCondition = "InfoKind == ETerTargetInfoKind::Armor && ArmorEndMode == ETerArmorInfoEndMode::DockBelowHealth", EditConditionHides))
    float ArmorLeaderHoldDuration = 2.0f;

    // --- 현재 아머 위치에서 체력바 아래로 이동하는 시간(초). 0이면 즉시 합류한다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Armor|Docking",
        meta = (ClampMin = "0", Units = "s", EditCondition = "InfoKind == ETerTargetInfoKind::Armor && ArmorEndMode == ETerArmorInfoEndMode::DockBelowHealth", EditConditionHides))
    float ArmorDockMoveDuration = 0.35f;

    // --- 합류 이동 커브. X=이동 시간 0~1, Y=진행률 0~1. 미지정 시 기본 감속.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Armor|Docking",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::Armor && ArmorEndMode == ETerArmorInfoEndMode::DockBelowHealth", EditConditionHides))
    TObjectPtr<UCurveFloat> ArmorDockMoveCurve;

    // --- 이 아머 WBP의 리드라인 위/아래 배치. 타겟 HUD의 값은 읽지 않는다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Armor|Layout",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::Armor", EditConditionHides,
            DisplayName = "Armor Widget Line Placement",
            ToolTip = "장갑 위젯의 리드라인 위/아래 배치. TargetInfo 설정과 독립적으로 적용합니다."))
    ETerInfoLinePlacement ArmorWidgetLinePlacement = ETerInfoLinePlacement::BelowLine;

    // --- 기존 대각선 또는 전체 타겟 중심→장갑 점 방향. 위젯 배치 규칙은 동일합니다.
    UPROPERTY(BlueprintReadWrite, Category = "Target Info|Armor|Layout",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::Armor", EditConditionHides,
            DisplayName = "Armor Leader Angle Mode",
            ToolTip = "기존 대각선 또는 전체 타겟 중심→장갑 점 방향. 위젯 배치 규칙은 동일합니다."))
    ETerLeaderAngleMode ArmorLeaderAngleMode = ETerLeaderAngleMode::InfoToMarkerDirection;

    // --- 장갑 정보의 표시 조합. 전체 타겟과 독립적으로 적용한다.
    UPROPERTY(BlueprintReadWrite, BlueprintSetter = SetArmorPresentation,
        Category = "Target Info|Armor|Presentation",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::Armor", EditConditionHides))
    FTerTargetInfoPresentation ArmorPresentation;

    // --- 이 위젯의 Armor List 인덱스. -1은 전체 타겟 정보입니다.
    UPROPERTY(Transient, BlueprintReadOnly, Category = "Target Info|Armor|State",
        meta = (ToolTip = "이 위젯의 Armor List 인덱스. -1은 전체 타겟 정보입니다."))
    int32 ArmorIndex = INDEX_NONE;

    // --- 아머 내용 WBP 또는 WBP_HUDSurface에 아머를 탑재한 외부 WBP.
    UPROPERTY(BlueprintReadOnly, Category = "Target Info|HUD|Children",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides,
            DisplayName = "Vertical Armor Widget Class",
            ToolTip = "아머 내용 WBP 또는 공통 효과 위젯에 아머 내용을 넣은 WBP. 블러·색수차는 효과 위젯에서 설정합니다."))
    TSubclassOf<UUserWidget> ArmorWidgetClass;

    // --- 속성 --------------------------------------------------------------------------------------
    // --- 플레이어 IMC에 연결된 액션. Started에서 전체 HUD를 토글합니다.
    UPROPERTY(BlueprintReadOnly, Category = "Target Info|HUD|Input",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides,
            DisplayName = "Toggle Input Action",
            ToolTip = "플레이어 IMC에 연결된 액션. Started에서 전체 HUD를 토글합니다."))
    TObjectPtr<UInputAction> ToggleInputAction;

    // --- 전체 적과 장갑 HUD의 초기 표시 여부입니다.
    UPROPERTY(BlueprintReadOnly, Category = "Target Info|HUD|Visibility",
        meta = (EditCondition = "InfoKind == ETerTargetInfoKind::WholeTarget", EditConditionHides,
            DisplayName = "HUD Enabled",
            ToolTip = "전체 적과 장갑 HUD의 초기 표시 여부입니다."))
    bool bTargetInfoEnabled = false;

    UPROPERTY(Transient, BlueprintReadOnly, Category = "Target Info|Runtime",
        meta = (DisplayName = "Info Kind", ToolTip = "현재 위젯이 전체 적인지 장갑인지 나타내는 읽기 전용 상태입니다."))
    ETerTargetInfoKind InfoKind = ETerTargetInfoKind::WholeTarget;

    UPROPERTY(Transient, BlueprintReadOnly, Category = "Target Info|Runtime",
        meta = (DisplayName = "Marker Phase", ToolTip = "현재 마커 연출 단계입니다."))
    ETerTargetMarkerPhase MarkerPhase = ETerTargetMarkerPhase::None;

    // --- 기존 에셋 저장값 호환용. 실행 중에는 각 WBP의 MarkerMaterial을 사용한다.
    UPROPERTY(BlueprintReadOnly, Category = "Target Info|Legacy",
        meta = (DisplayName = "Armor Marker Material",
            ToolTip = "장갑 마커 UI 머티리얼. 기존 저장 데이터 호환용. 현재는 이 WBP의 Marker Material을 사용합니다."))
    TObjectPtr<UMaterialInterface> ArmorMarkerMaterial;

    // --- 기존 에셋 저장값 호환용. 실행 중에는 각 WBP의 LeaderMaterial을 사용한다.
    UPROPERTY(BlueprintReadOnly, Category = "Target Info|Legacy",
        meta = (DisplayName = "Armor Leader Material",
            ToolTip = "장갑 리드라인 UI 머티리얼. 기존 저장 데이터 호환용. 현재는 이 WBP의 Leader Material을 사용합니다."))
    TObjectPtr<UMaterialInterface> ArmorLeaderMaterial;

    // --- BP 공개 함수 / 대상 제어와 표시 설정

    // --- Actor의 가시 메시를 회피 대상으로 등록한다. 숨겨진 Actor는 등록을 유지하되 피하지 않는다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Appearance|Avoidance")
    void RegisterAvoidanceActor(AActor* Actor);

    UFUNCTION(BlueprintCallable, Category = "Target Info|Appearance|Avoidance")
    void UnregisterAvoidanceActor(AActor* Actor);

    // --- 회피할 실제 패널을 등록한다. 전체 화면 WBP를 등록하면 화면 전체가 장애물이 된다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Appearance|Avoidance")
    void RegisterAvoidanceWidget(UWidget* Widget);

    UFUNCTION(BlueprintCallable, Category = "Target Info|Appearance|Avoidance")
    void UnregisterAvoidanceWidget(UWidget* Widget);

    // --- 추가 회피 등록만 해제한다. 몬스터와 플레이어의 기본 회피는 유지한다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Appearance|Avoidance")
    void ClearAvoidanceTargets();

    // --- 호출한 위젯의 연출만 변경하고 처음부터 재생한다. 다른 위젯 설정에는 영향을 주지 않는다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Appearance|Marker")
    void SetCornerScanSettings(FTerTargetCornerScanSettings Settings);

    // --- 이 위젯의 머티리얼만 변경한다. 타겟/아머 WBP의 머티리얼은 서로 덮어쓰지 않는다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Appearance|Materials")
    void SetWidgetMaterials(UMaterialInterface* Marker, UMaterialInterface* Leader);

    // --- 배경 머티리얼을 변경한다. nullptr이면 연결된 Image의 리소스를 비운다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Appearance|Materials")
    void SetBackgroundMaterial(UMaterialInterface* Material);

    // --- Designer의 배경 Image를 연결한다. 부모·슬롯·크기·순서·가시성은 변경하지 않는다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Bindings")
    void BindBackgroundImage(UImage* Image);

    // --- BP Overlay에 배치한 전용 코너스캔 View를 연결한다. 레이아웃은 BP가 관리한다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Bindings")
    void BindCornerScanMarker(UTerTargetCornerScanWidget* Marker);

    UFUNCTION(BlueprintPure, Category = "Target Info|Target|Bounds")
    bool GetTargetScreenBounds(FVector2D& Min, FVector2D& Max) const;

    // --- 함수 --------------------------------------------------------------------------------------
    // --- 표시할 TargetVM. nullptr이면 구독과 아머 위젯을 해제하고 정보를 숨긴다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Target|Control")
    void SetLockOnTarget(UTerTargetInfoViewModel* NewTarget);

    UFUNCTION(BlueprintPure, Category = "Target Info|Target|ViewModel")
    UTerTargetInfoViewModel* GetTargetViewModel() const { return TargetViewModel; }

    // --- 락온 연출의 불투명도/숨김과 독립적인 BP 패널을 연결한다. 패널 구성·배치는 BP 책임이다.
    UFUNCTION(BlueprintCallable, Category="Target Info|Boss")
    void BindBossHealthPanel(UUserWidget* Panel);

    UFUNCTION(BlueprintPure, Category="Target Info|Target|Health")
    ETerTargetHealthPlacement GetEffectiveHealthBarPlacement() const;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Target Info|Boss")
    TObjectPtr<UUserWidget> BossHealthPanel;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Target Info|Boss")
    TObjectPtr<UTerTargetInfoViewModel> BossViewModel;

    // --- BP View Binding의 텍스트 목적지. 원문만 받아 기존 복호화 연출을 유지한다.
    UFUNCTION(BlueprintCallable, Category="Target Info|Bindings")
    void SetTargetDisplayName(FText Text);

    UFUNCTION(BlueprintCallable, Category="Target Info|Bindings")
    void SetTargetHealthText(FText Text);

    UFUNCTION(BlueprintCallable, Category="Target Info|Bindings")
    void SetTargetMarkerSummary(FText Text);

    UFUNCTION(BlueprintCallable, Category="Target Info|Bindings")
    void SetTargetShieldSummary(FText Text);

    UFUNCTION(BlueprintCallable, Category = "Target Info|Target|Control")
    void ClearLockOnTarget();

    // --- 마지막 표시를 유지한 채 타겟·아머를 시간차 블링크로 숨기고 끝나면 대상을 해제한다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Target|Control")
    void HideLockOnTarget();

    UFUNCTION(BlueprintPure, Category = "Target Info|Target|Control")
    UTerTargetInfoViewModel* GetLockOnTarget() const;

    // --- 락온 on/off 재표시용. 현재 모드의 마커·리드라인·문자 복원 연출을 재설정한다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Target|Animation")
    void PlayLockOnAnimation();

    // --- 전체 타겟 박스가 소멸·축소를 시작할 때 최초 입장 완료를 한 번 알린다.
    UPROPERTY(BlueprintAssignable, Category = "Target Info|Target|Animation")
    FTerLockOnEntryFinished OnLockOnEntryFinished;

    // --- 타겟 교체용. 박스 연출을 건너뛰고 리드라인 블링크와 모든 정보 텍스트를 다시 재생한다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Target|Animation")
    void PlayTargetChangeAnimation();

    // --- 이름·체력 배치를 런타임에 변경한다. 장갑 정보의 배치는 유지한다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Target|Health")
    void SetHealthBarPlacement(ETerTargetHealthPlacement Placement);

    // --- 실행 중 표시 조합을 변경하고 해당 정보의 시작 연출을 다시 재생한다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Target|Presentation")
    void SetTargetPresentation(FTerTargetInfoPresentation Settings);

    // --- 호출한 아머 위젯의 표시 조합만 변경한다. 타겟 HUD에는 적용하지 않는다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Armor|Presentation")
    void SetArmorPresentation(FTerTargetInfoPresentation Settings);

    UFUNCTION(BlueprintCallable, Category = "Target Info|HUD|Visibility")
    void SetTargetInfoEnabled(bool bEnabled);

    UFUNCTION(BlueprintCallable, Category = "Target Info|HUD|Visibility")
    void ToggleTargetInfo();

    // --- 기존 BP 호환용. 호출한 위젯의 두 머티리얼만 변경하며 아머 인수는 사용하지 않는다.
    UFUNCTION(BlueprintCallable, Category = "Target Info|Legacy",
        meta = (DeprecatedFunction, DeprecationMessage = "Use SetWidgetMaterials on each widget."))
    void SetInfoMaterials(UMaterialInterface* TargetMarker, UMaterialInterface* TargetLeader,
        UMaterialInterface* ArmorMarker, UMaterialInterface* ArmorLeader);

protected:
    virtual void NativePreConstruct() override;
    // --- 함수 --------------------------------------------------------------------------------------
    // Widget 생명주기
    void HandleDefaultLeaderLoaded();
    TSharedPtr<FStreamableHandle> DefaultLeaderLoadHandle;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
        const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

    // --- 속성 --------------------------------------------------------------------------------------
    // WBP 컨트롤 바인딩
    // --- Designer에서 같은 이름의 Image를 배치하면 자동 연결한다. 다른 이름은 BindBackgroundImage로 연결한다.
    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Target Info|Bindings")
    TObjectPtr<UImage> BackgroundImage;

    // --- 같은 이름의 전용 위젯을 Designer에 배치하면 자동 연결한다.
    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Target Info|Bindings")
    TObjectPtr<UTerTargetCornerScanWidget> CornerScanMarker;
    // --- 전체 화면 Canvas/Overlay의 직접 자식 정보 컨테이너. 없으면 InfoContent를 사용합니다.
    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional,
            DisplayName = "Info Panel",
            ToolTip = "전체 화면 Canvas/Overlay의 직접 자식 정보 컨테이너. 없으면 InfoContent를 사용합니다."),
            Category = "Target Info|Bindings")
    TObjectPtr<UWidget> InfoPanel;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional,
            DisplayName = "Target Name",
            ToolTip = "정보 원천의 이름을 표시할 TextBlock입니다."),
            Category = "Target Info|Bindings")
    TObjectPtr<UTextBlock> TargetName;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional,
            DisplayName = "Target Health",
            ToolTip = "정보 원천의 체력 비율을 표시할 ProgressBar입니다."),
            Category = "Target Info|Bindings")
    TObjectPtr<UProgressBar> TargetHealth;

    // --- 일반 몬스터의 합산 아머 표시. BP에서 체력바 바로 아래에 배치한다.
    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Target Info|Bindings")
    TObjectPtr<UUserWidget> NormalArmorLayout;

    // --- HP 바와 테두리를 함께 점멸할 컨테이너. 없으면 WBP_TargetHPInfoWidget 또는 TargetHealth를 쓴다.
    UPROPERTY(BlueprintReadOnly, Category = "Target Info|Bindings", meta = (BindWidgetOptional))
    TObjectPtr<UWidget> TargetHealthPanel;

    // --- BP에 배치한 선택바. T_SelectionBar 브러시·폭·색상은 Designer가 소유한다.
    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional), Category = "Target Info|Bindings")
    TObjectPtr<UImage> ArmorSelectionIndicator;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional,
            DisplayName = "Target Health Text",
            ToolTip = "현재 체력과 최대 체력을 표시할 TextBlock입니다."),
            Category = "Target Info|Bindings")
    TObjectPtr<UTextBlock> TargetHealthText;

    // --- Designer에 미리 배치한 스캔 정보 WBP. 네모 위치와 생성·소멸 타이밍을 따라간다.
    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional),
        Category = "Target Info|Bindings")
    TObjectPtr<UWidget> MarkerInfoPanel;

    // --- 선택한 WBP의 MarkerNameText. Designer에서 이름을 유지해야 데이터가 연결된다.
    UPROPERTY(Transient, BlueprintReadOnly,
        Category = "Target Info|Bindings")
    TObjectPtr<UTextBlock> MarkerNameText;

    // --- 선택한 WBP의 TargetShieldText. S/H/W 쉴드 합계를 표시한다.
    UPROPERTY(Transient, BlueprintReadOnly,
        Category = "Target Info|Bindings")
    TObjectPtr<UTextBlock> TargetShieldText;

    // --- 선택한 WBP의 TargetDistanceText. 플레이어 Pawn과 적 Actor 간 미터 거리를 표시한다.
    UPROPERTY(Transient, BlueprintReadOnly,
        Category = "Target Info|Bindings")
    TObjectPtr<UTextBlock> TargetDistanceText;

    // --- 장갑 ViewModel도 직접 SetText 대신 원문만 전달하여 복원 연출을 유지한다.
    void SetInfoText(UTextBlock* Text, const FText& FinalText, int32 Row,
        bool bMarkerText = false);

    // --- 현재 정보 갱신. Armor 전용 View는 ViewModel로 데이터를 반영한다.
    UFUNCTION()
    virtual void HandleInfoChanged();

    // Widget 변경 이벤트
    // --- 타겟 데이터 변경 시 BP 레이아웃을 갱신한다. nullptr이면 모든 타겟 정보를 비운다.
    UFUNCTION(BlueprintImplementableEvent, Category = "Target Info|Events")
    void OnTargetInfoChanged(UTerTargetInfoViewModel* Target);

    // --- BP가 독립 패널의 Manual ViewModel을 연결한다. nullptr이면 보스 패널 데이터를 비운다.
    UFUNCTION(BlueprintImplementableEvent, Category="Target Info|Boss")
    void OnBossTargetChanged(UTerTargetInfoViewModel* Target);

private:
    UPROPERTY(Transient)
    TObjectPtr<UUserWidget> HUDRoot;

    friend class UTerArmorInfoWidget;
    friend class FTerTargetTextRevealTest;
    friend class FTerTargetPresentationTest;
    friend class FTerLockOnEntryTest;
    friend class FTerTargetArmorDockingTest;
    friend class FTerArmorSignalLossTest;
    friend class FTerCombinedArmorTextDockingTest;
    friend class FTerTargetHUDUpdateCacheTest;
    friend class FTerTargetRankHealthTest;

    // --- 함수 --------------------------------------------------------------------------------------
    // Target / Armor 정보 갱신
    // --- 장갑 목록 변경 시 기존 자식 위젯을 정리한다.
    UFUNCTION()
    void HandleArmorListChanged();
    void HandleLockOnTargetChangedMessage(FGameplayTag Channel,
        const FTerLockOnTargetChangedMessage& Message);

    // --- 보스 HP: 락온 대상과 독립된 구독·표시 수명
    void HandleBossEncounter(FGameplayTag Channel, const FTerBossEncounterMessage& Message);
    void ClearBossEncounter();
    void RefreshBossHealthPanel();
    bool ShouldShowBossHealthPanel() const;
    void RefreshTargetProfile();
    void RequestDefaultProfile();
    void HandleDefaultProfileLoaded();
    void ApplyDefaultProfile();
    void RefreshToggleInput();
    const UTerTargetInfoProfile* GetTargetProfile() const;
    const FTerTargetInfoScanSequence* GetScanSequence() const;
    void UpdateArmorScreenOrder(const FGeometry& Geometry, float DeltaTime,
        const FTerTargetInfoScanSequence& Sequence);
    // 파츠 아머 패널 위치를 정한다. 본에서 3D 꺾임점 방향으로 뻗는 리드라인이 패널 높이에서 꺾여 들어가도록
    // 좌우로 나눠 행을 쌓는다. 자리가 없는 패널은 목표를 비워 체력 패널 아래 합류로 넘긴다.
    void UpdateArmorLeaderLayout(const FGeometry& Geometry, const FTerTargetInfoScanSequence& Sequence);
    bool UsesCombinedArmor() const;
    bool IsArmorLeaderRouteClear(const FVector2D& Position, const FVector2D& PanelSize) const;
    void BuildArmorLeaderRoute(const FVector2D& Position, const FVector2D& PanelSize,
        FVector2D& Start, FVector2D& Bend, FVector2D& End, FVector2D& Connection) const;
    FBox2D ProjectProfileArea(const FGeometry& Geometry) const;
    bool ProjectProfileHealthAnchor(const FGeometry& Geometry, FVector2D& OutPosition) const;

    TSharedPtr<FStreamableHandle> DefaultProfileLoad;
    TSharedPtr<FStreamableHandle> DefaultProfileAssetsLoad;
    TWeakObjectPtr<const UTerTargetInfoProfile> DefaultProfile;
    TWeakObjectPtr<UTerTargetInfoProfileComponent> TargetProfileSource;
    TWeakObjectPtr<UTerTargetInfoProfileComponent> BossProfileSource;
    TWeakObjectPtr<const UTerTargetInfoProfile> ActiveTargetProfile;
    TWeakObjectPtr<USkeletalMeshComponent> ProfileMesh;
    TArray<FName> ProfileAreaBones;
    FName ProfileHealthBone;
    TOptional<FVector2D> ProfileHealthScreenLocation;
    TOptional<FBox2D> ArmorReferenceScreenBounds;
    bool bBossPanelShown = false;
    // --- 별도 보스 HP를 표시 중인 동일 대상인지 판정한다. 아머도 이 BP 패널에 합류한다.
    bool UsesBossHealthPanel() const;
    // --- BP 패널 영역을 HUD 좌표계로 변환한다. 첫 배치 전에는 기존 상단 목적지를 사용한다.
    FBox2D GetBossHealthPanelBounds(const FGeometry& Geometry) const;
    UFUNCTION()
    void HandleBossHealthChanged();
    UFUNCTION()
    void HandleBossDestroyed(AActor* Actor);

    // Widget 프레임 갱신 / Armor 자식 관리
    // --- 전체 HUD 한 프레임의 바운드·배치·연출 순서를 실행한다.
    void UpdateDisplay(const FGeometry& Geometry, float DeltaTime);
    // --- 장갑 인덱스별 위젯과 최초 연출 설정을 생성한다.
    void CreateArmorWidgets(UTerTargetInfoViewModel* Target);
    // --- 장갑 우선순위를 정렬하고 높이 구간을 예약하며 갱신한다.
    void UpdateArmorWidgets(const FGeometry& Geometry, float DeltaTime);
    // --- 자식 위젯의 구독을 해제하고 화면에서 제거한다.
    void ClearArmorWidgets();

    // --- 리드라인 유지 → 커브 이동 → 체력 패널 추적. 기존 연출 모드는 변경하지 않는다.
    void UpdateArmorDocking(const FGeometry& Geometry, float DeltaTime);
    void ResetArmorDocking();
    void UpdateArmorSelectionIndicator(const FGeometry& Geometry, float DeltaTime);
    void ResetArmorSelectionIndicator();
    float GetArmorDockProgress() const;
    bool UpdateArmorDockPlacement(const FGeometry& Geometry, float DeltaTime);
    // --- 실제 아머 행 높이만큼 체력 패널 공간을 확보하고 합류 위치를 계산한다.
    void UpdateHealthDocking(const FGeometry& Geometry, float DeltaTime);
    FVector2D GetArmorDockGoal(const UTerTargetInfoWidget* Armor,
        const FGeometry& Geometry) const;
    FVector2D GetInfoPanelPosition(const FGeometry& Geometry) const;

    // 바운드: 월드 투영 / 플레이어 / 등록 회피 대상
    // --- 현재 정보 바운드를 투영하고 부모 또는 로컬 회피 영역을 연결한다.
    void UpdateScreenBounds(const FGeometry& Geometry);
    // --- 월드 AABB의 8개 모서리를 HUD 로컬 좌표로 투영한다.
    FBox2D ProjectWorldBounds(const FBox& Bounds, const FGeometry& Geometry,
        bool bAllowPartial) const;
    // --- 로컬 플레이어의 가시 메시만 회피 바운드로 모은다.
    void UpdatePlayerScreenBounds(const FGeometry& Geometry);
    // --- 등록 Actor·Widget 중 현재 보이는 회피 영역을 수집한다.
    void UpdateExtraAvoidanceBounds(const FGeometry& Geometry);

    // 배치: 회피 시간 / 경유점 / 일반 및 대체 위치
    // --- 일반 위치 후보를 선정하고 수평 보정·회피·이동 보간을 적용한다.
    void UpdateInfoPlacement(const FGeometry& Geometry, float DeltaTime);
    // --- 상단 15% 진입 후 목적지에 도착하면 최소 2초 유지하고 기본 배치로 복귀한다.
    void UpdateHealthAutoPlacement(const FGeometry& Geometry, float DeltaTime);
    // --- 이름·체력 패널을 중앙 상단 또는 타겟 상단 목적지로 보간한다.
    void UpdateFixedInfoPlacement(const FGeometry& Geometry, float DeltaTime);

    FVector2D GetHealthScreenTopPosition(const FGeometry& Geometry) const;
    // --- 모든 패널 이동에서 동일한 속도와 음수 DeltaTime 처리를 사용한다.
    double GetInfoFollowAlpha(float DeltaTime) const;
    // --- 현재 WBP 역할의 표시 설정만 사용한다. 부모의 연출 설정은 읽지 않는다.
    const FTerTargetInfoPresentation& GetPresentation() const;
    bool IsInfoAttached() const;
    // --- 개체별 연속 접촉 시간을 갱신하고 외곽 회피 대기를 판정한다.
    bool ShouldWaitForAvoidance(const FBox2D& PanelBounds, const FBox2D& MonsterAvoidBounds,
        const FBox2D& PlayerAvoidBounds, const TArray<FBox2D>& ImmediateObstacles,
        bool bOutsideSafeArea, float DeltaTime);
    // --- 패널 또는 이동 영역이 장애물과 겹치지 않는지 검사한다.
    static bool IsPlacementAreaClear(const FBox2D& Area, const TArray<FBox2D>& Obstacles);
    // --- 직선 이동이 막히면 화면 안의 안전한 모서리 경유점을 찾는다.
    static FVector2D FindInfoMovementWaypoint(const FVector2D& PreviousPosition, const FVector2D& Goal,
        const FVector2D& PanelSize, const FVector2D& HUDSize,
        const TArray<FBox2D>& Obstacles);
    // --- 일반 배치가 불가능한 전체 TargetInfo를 중앙 상단으로 보간한다.
    void UpdateFallbackInfoPlacement(const FGeometry& Geometry, float DeltaTime);
    // --- Canvas와 Overlay의 정보 패널 위치를 같은 기준으로 반영한다.
    void SetInfoPanelPosition(FVector2D Position);
    bool IsHealthInfoFixed() const;
    // --- 부착 정보 테두리만 독립적으로 깜빡이며 제거한다. 패널 내용은 유지한다.
    void UpdateInfoBorder(float DeltaTime);
    float GetInfoBorderAlpha() const;
    void PaintInfoBorder(const FGeometry& Geometry, FSlateWindowElementList& OutDrawElements,
        int32 LayerId, const FLinearColor& Tint) const;

    // 연출: 머티리얼 / 토글 / 마커 / 정보 패널
    // --- 현재 머티리얼 설정으로 MID와 Slate 브러시를 갱신한다.
    void RefreshMaterials();
    // --- Tab 표시/숨김 시간차와 블링크를 처리한다.
    void UpdateToggleAnimation(float DeltaTime);
    // --- 최초 또는 재표시 상태에 맞춰 연출 시계를 초기화한다.
    void ResetMarkerAnimation();
    void ResetLeaderAnimation();
    // --- 현재 WBP의 독립 시계와 커브로 마커 모양과 크기를 갱신한다.
    void UpdateMarker(float DeltaTime);
    // --- 내부 점 도착, 스캔 정보 시작, 외부 코너 소멸 시점을 한 기준으로 계산한다.
    float GetScanInnerExpandDuration() const;
    float GetScanInnerArrivalTime() const;
    float GetScanInnerEndTime() const;
    float GetScanEraseStartTime() const;
    float GetScanEraseDuration() const;
    bool IsScanInfoReady() const;
    bool IsLeaderReady() const;
    // --- 진행 커브를 0~1로 제한하고 시작/종료 값을 보장한다. 점멸 커브는 별도로 평가한다.
    static float EvaluateScanProgress(const UCurveFloat* Curve, float Time, bool bEaseOut = false);
    void UpdateCornerScanMarker(const FGeometry& Geometry, float DeltaTime = 0.0f);
    // --- 선→박스→내용의 최초 패널 연출을 진행한다.
    void UpdateInfoReveal(float DeltaTime);
    // --- 최소 두께를 반영한 코너 마커 두께를 반환한다.
    float GetLineThickness() const;
    // --- 리드라인 머테리얼과 패널 연결선에 사용할 두께를 반환한다.
    float GetLeaderThickness() const;
    // --- 리드라인·내용·토글이 공유하는 블링크 강도를 반환한다.
    static float GetBlinkPulse(float Progress);

    // --- 문자 복원 / 스캔 정보 표시
    // --- 리드라인 패널과 독립된 임시 정보 위젯을 네모의 생성·소멸 단계에 맞춘다.
    // --- BP에 사전 배치된 스캔 패널의 텍스트·시각 요소만 연결한다.
    void BindTargetInfoRows();
    void CacheScanInfoVisuals(UWidget* Widget);
    int32 GetScanInfoVisualRow(const UWidget* Widget) const;
    void UpdateScanInfoVisuals();
    void UpdateMarkerInfo(float DeltaTime = 0.0f);
    float GetScanInfoRowAppearAlpha(float Age) const;
    static float GetTextAppearAlpha(float Age, float Duration, float BlinkInterval);
    static float GetScanInfoRowDelay(int32 Row, int32 Seed, float Interval);
    static float GetScanInfoBlinkPeriod(float Duration, float Interval);
    float GetScanInfoDisappearDuration() const;
    float GetScanInfoDisappearStaggerWindow() const;
    float GetScanInfoRowDisappearDuration() const;
    float GetScanInfoRevealEndTime() const;
    float GetScanInfoRowDisappearAlpha(int32 Row, int32 Seed) const;
    // --- 이름·HP·쉴드는 데이터 이벤트로 갱신하고, 거리만 표시 중 매 프레임 추적한다.
    void RefreshTargetDistanceText();
    void UpdateTextReveal(float DeltaTime);
    void ResetTextReveal();
    // --- 타겟·아머 각각의 현재 연출에 맞는 복호화 시간을 선택한다.
    virtual float GetTextRevealDuration(bool bScanInfo = false) const;
    // --- 행의 시작 지연을 원문 갱신과 매 프레임 복원에서 동일하게 적용한다.
    float GetTextRowDelay(const FTerTargetTextLine& Line) const;
    static FText MakeShieldSummary(const UTerTargetInfoViewModel* Target);
    static FString MakeScrambledText(const FString& Text, float Progress,
        const FString& Characters, int32 RevealSeed = 0);
    static FString MakeScrambledText(const TArray<FString>& Glyphs,
        const TArray<float>& RestoreProgress, const TArray<FString>& RandomGlyphs, float Progress);
    // --- 한글 조합·이모지 경계를 보존하며 글자별 복원 시점과 점멸을 계산한다.
    static TArray<FString> SplitTextCharacters(const FString& Text);
    // --- 복원 위치는 섞고, 시점은 30~100%에 배분하여 후반으로 갈수록 간격을 줄인다.
    static TArray<float> GetGlyphRestoreProgress(const TArray<FString>& Letters, int32 Seed);
    // --- 시드 변경은 복원 순서만, 표시 문자열 변경은 표시 글자 캐시만 갱신한다.
    static void PrepareGlyphCache(FTerTargetTextLine& Line);
    float GetGlyphAnimationEndTime(bool bMarkerText) const;
    void UpdateGlyphBlink(FTerTargetTextLine& Line, float Age);
    // --- 원래 TextBlock 배치를 유지하고 글자별 복호화·점멸 알파를 Slate에 적용한다.
    int32 PaintGlyphText(const FPaintArgs& Args, const FSlateRect& CullingRect,
        FSlateWindowElementList& DrawElements, int32 LayerId,
        const FWidgetStyle& Style, bool bParentEnabled) const;

    // 리드라인: 연결 모서리 / 방향 / 점 계산
    // --- 연결점을 계산하고 표시 각도·블링크·머티리얼을 갱신한다.
    void UpdateLeader(const FGeometry& Geometry, float DeltaTime);
    // --- 전체/장갑에 맞는 위젯 상하 연결 설정을 반환한다.
    ETerInfoLinePlacement GetInfoLinePlacement() const;
    // --- 전체 타겟 중심에서 장갑 점으로 향하는 절댓값 방향을 반환한다.
    FVector2D GetArmorLeaderDirection() const;
    // --- 리드라인이 출발하는 그려진 ㄱ자 영역. 아머는 Corner Line Padding/Inset Ratio를 반영한다.
    FBox2D GetLeaderStartBounds(float Scale) const;
    // --- 시작·꺾임·끝·위젯 연결점을 계산하고 연결 변경을 보간한다.
    void GetLeaderPoints(const FGeometry& Geometry, float DeltaTime, FVector2D& Start,
        FVector2D& Elbow, FVector2D& End, FVector2D& Connection);

    // --- 속성 --------------------------------------------------------------------------------------
    // --- 문자 복원 / 줄별 소멸 시계
    UPROPERTY(Transient)
    TArray<FTerTargetTextLine> TextLines;

    UPROPERTY(Transient)
    TArray<FTerTargetScanVisual> ScanInfoVisuals;
    float TextRevealElapsed = 0.0f; // 리드라인 이름·체력 복원 경과 시간
    int32 LastTextShuffleStep = INDEX_NONE; // 같은 프레임 구간의 중복 문자 교체 방지
    bool bTextRevealStarted = false; // 패널 내용 표시 단계에서 시계 시작
    float MarkerTextElapsed = 0.0f; // 스캔 정보 세 줄의 독립 복원 경과 시간
    int32 LastMarkerTextShuffleStep = INDEX_NONE; // 스캔 정보의 마지막 문자 교체 구간
    bool bMarkerTextStarted = false; // 임시 정보 위젯이 보일 때 시계 시작
    float ScanInfoDisappearElapsed = -1.0f; // 마커 종료와 독립된 줄별 소멸 시계. 음수는 대기
    FString CachedScrambleCharacters;
    TArray<FString> ScrambleGlyphs; // BP 문자 목록이 변경될 때만 경계를 계산한다

    // --- 아머 위젯 수명과 순차 등장 -----------------------------
    UPROPERTY(Transient)
    TArray<TObjectPtr<UTerTargetInfoWidget>> ArmorWidgets; // 인덱스로 전체 TargetInfo를 공유하는 장갑 UI 목록
    TWeakObjectPtr<UTerTargetInfoWidget> ParentHUD; // 장갑 UI를 관리하는 전체 HUD의 약한 참조
    FBox TargetWorldBounds = FBox(ForceInit); // 장갑 높이 정렬에 사용하는 실제 월드 바운드
    bool bArmorWidgetsCreated = false; // 목록의 최초 생성 완료 여부
    float ArmorRevealElapsed = 0.0f; // 전체 마커 완성 이후 경과 시간
    float ArmorStartDelay = 0.0f; // 이 장갑 항목의 시작 시간차
    // --- 아머 프레임 작업 배열 -----------------------------
    TArray<UTerTargetInfoWidget*> OrderedArmorScratch;
    TArray<FBox2D> ArmorPanelScratch;
    TArray<UTerTargetInfoWidget*> ArmorLeaderLayoutScratch;
    TArray<FBox2D> ArmorLeaderBlockScratch;

    // --- 아머 화면 배치와 리드라인 -----------------------------
    FBox2D ArmorLeaderClipBounds = FBox2D(ForceInit);
    TOptional<FVector2D> ArmorLeaderAnchor;
    FVector2D ArmorOrderAnchor = FVector2D::ZeroVector;
    FVector2D ArmorPlacementWeight = FVector2D::ZeroVector;
    double ArmorDepthWeight = 0.0;
    float ArmorReorderElapsed = 0.0f;
    bool bArmorOrderCaptured = false;
    bool bArmorOrderUpdated = false;
    TOptional<FVector2D> ArmorPanelGoalRatio;
    float ArmorPlacementRetryElapsed = 0.0f;
    // 부모가 매 프레임 계산한 패널 목표 위치. 비어 있으면 자리가 없어 체력 패널 아래로 합류한다.
    TOptional<FVector2D> ArmorLeaderGoal;
    int8 ArmorLeaderSide = 0; // 패널이 놓이는 쪽. -1 왼쪽, 1 오른쪽, 0 미배정
    int32 ArmorLeaderRank = INDEX_NONE; // 같은 쪽 패널들의 행 순서. 프레임 사이에 유지해 행이 뒤바뀌지 않게 한다.
    FVector2D ArmorLeaderDirection = FVector2D::ZeroVector; // 본 → 3D 꺾임점 투영의 화면 방향(단위 벡터)
    double ArmorLeaderElbowDistance = 0.0; // 본에서 3D 꺾임점 투영까지의 화면 거리 (HUD 로컬 단위)
    // 높이 보정을 반대쪽으로 준 두 번째 3D 꺾임점. 기본 방향으로 자리가 없을 때 쓴다.
    FVector2D ArmorLeaderAltDirection = FVector2D::ZeroVector;
    double ArmorLeaderAltElbowDistance = 0.0;
    bool bArmorLeaderUseAlt = false; // 배치가 기본 3D 방향이 아닌 다른 방향 후보를 골랐는지 (디버그 표시용)
    TOptional<double> ArmorLeaderLastLineY; // 직전 프레임의 연결선 높이. 다음 프레임에 먼저 시도해 자리가 흔들리지 않게 한다.
    double ArmorLeaderLanding = 0.0; // 패널 앞 수평 착지선 최소 길이 (HUD 로컬 단위)
    double ArmorLeaderDebugGap = 0.0; // 디버그 표시용: 마지막 배치의 화면 가장자리 여백 (HUD 로컬 단위)
#if !UE_BUILD_SHIPPING
    bool bWasArmorLayoutDebugDrawn = false;
    int32 PaintArmorLayoutDebug(const FGeometry& Geometry, FSlateWindowElementList& OutDrawElements,
        int32 LayerId) const;
#endif

    // --- 아머 리드라인 등장과 도킹 -----------------------------
    bool bArmorLeaderDrawn = false;
    float ArmorLeaderDrawElapsed = 0.0f;
    bool bArmorDockedOnce = false;
    bool bCombinedArmorRevealed = false;
    enum class EArmorDockPhase : uint8
    {
        Leader,
        Moving,
        Docked
    };
    EArmorDockPhase ArmorDockPhase = EArmorDockPhase::Leader;
    float ArmorLeaderElapsed = 0.0f; // 내용과 리드라인이 표시된 상태의 유지 시간
    float ArmorDockElapsed = 0.0f; // 합류 이동 시간
    FVector2D ArmorDockStartRatio = FVector2D::ZeroVector; // 이동 시작 좌표의 화면 비율
    float ArmorDockLeaderAlpha = 0.0f; // 합류 시작 시 리드라인 불투명도
    int32 ArmorDockOrder = INDEX_NONE; // 합류 시작 순서. 이미 합류한 행의 순서를 유지한다.
    int32 NextArmorDockOrder = 0; // 전체 HUD가 할당하는 다음 합류 순서

    // --- 아머 락온 포커스와 선택 표시 -----------------------------
    enum class EArmorFocusPhase : uint8
    {
        None,
        MovingOut,
        Visible
    };
    EArmorFocusPhase ArmorFocusPhase = EArmorFocusPhase::None;
    float ArmorFocusElapsed = 0.0f;
    FVector2D ArmorFocusStartRatio = FVector2D::ZeroVector;
    FName LastArmorFocusSelection;
    FName PendingArmorFocusSelection;
    void UpdateArmorFocusSelection();
    bool BeginArmorFocus();
    void ReturnArmorFocus();
    void UpdateArmorFocus(const FGeometry& Geometry, float DeltaTime);
    float GetArmorFocusOpacity() const;
    float GetArmorFocusHoldDuration() const;
    TWeakObjectPtr<UTerTargetInfoWidget> SelectedArmorRow;
    FVector2D ArmorSelectionStart = FVector2D::ZeroVector;
    FVector2D ArmorSelectionPosition = FVector2D::ZeroVector;
    float ArmorSelectionMoveElapsed = 0.0f;
    float ArmorSelectionBlinkElapsed = 0.0f;

    // --- 체력 패널 도킹 여백 -----------------------------
    float HealthDockLift = 0.0f; // 체력 패널의 현재 상승 거리(HUD 로컬 단위)
    float HealthDockLiftStart = 0.0f;
    float HealthDockLiftGoal = 0.0f;
    float HealthDockElapsed = 0.0f;
    // Widget: 런타임 머티리얼 / 그리기 데이터
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> MarkerMID; // 전체 또는 장갑의 마커 동적 머티리얼
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> LeaderMID; // 전체 또는 장갑의 리드라인 동적 머티리얼
    FSlateBrush LeaderBrush; // 리드라인을 Slate로 그리는 브러시
    // --- 연결선의 최종 셰이더 입력만 비교한다. MID 교체 시 전체 입력을 다시 전달한다.
    struct FLeaderMaterialOutput
    {
        TWeakObjectPtr<UMaterialInstanceDynamic> Material;
        FLinearColor Vectors[4];
        float Thickness = 0.0f;
        bool bWritten = false;
    };
    FLeaderMaterialOutput LeaderMaterialOutput;
    int32 WriteLeaderMaterialParameters(const FVector2D& Start, const FVector2D& Bend,
        const FVector2D& End, float Scale, float Thickness);
    // 리드라인 연결 위치 및 기울기 보간
    FBox2D LeaderBounds = FBox2D(ForceInit); // 리드라인 브러시의 화면 영역
    bool bLeaderConnectionInitialized = false; // 연결점 보간의 초기화 여부
    double LeaderConnectionRatio = 0.0; // 좌우 연결 모서리의 보간 비율
    double LeaderConnectionVerticalRatio = 0.0; // 상하 연결 가장자리의 보간 비율
    bool bLeaderAngleInitialized = false; // 방향 기반 기울기 보간의 초기화 여부
    double LeaderDiagonalRun = 0.0; // 보간 중인 대각선의 수평 길이
    // 마커 및 리드라인 연출 상태
    bool bReusingCompletedLockOnEntry = false;
    bool bTargetChangeAnimation = false; // 타겟 교체 시 박스를 생략하고 텍스트만 재생하는 상태
    bool bInfoDetached = false; // 이번 시작 연출의 패널 분리 완료 여부
    bool bWasInfoBorderAttached = false; // 직전 갱신에서 실제 상자에 부착되어 있던 테두리
    float InfoBorderFadeElapsed = -1.0f; // 음수는 소멸 연출 비활성
    float ScanExitAt = -1.0f;
    float ScanElapsed = 0.0f; // Corner Scan 전체 연출의 독립 경과 시간
    bool bLockOnEntryPending = false;
    // 이미 락온 연출을 끝낸 적을 다시 락온했을 때 진입 연출 없이 아머를 바로 체력 패널 아래로 합류시킨다.
    void SkipArmorEntryToDock(const FGeometry& Geometry);
    float MarkerExpansion = 0.0f; // 마커 바운드 확장 비율
    bool bLeaderVisible = false; // 각도 조건으로 결정된 리드라인 목표 표시 여부
    float LeaderElapsed = 0.0f; // 리드라인 표시 전환의 경과 시간
    float LeaderStartAlpha = 0.0f; // 리드라인 전환 시작 알파
    float LeaderAlpha = 0.0f; // 현재 리드라인 표시 알파
    // Tab 표시 / 숨김 시간차
    float ToggleElapsed = 0.0f; // Tab 전환의 경과 시간
    float ToggleDelay = 0.0f; // 장갑별 Tab 전환 지연
    float ToggleStartOpacity = 1.0f; // 숨김 전환 시작 시 위젯 불투명도
    bool bToggleAnimating = false; // Tab 표시 전환 진행 여부
    bool bClearTargetAfterHide = false; // 숨김 완료 후 타겟 구독과 아머 위젯 정리
    // 최초 정보 패널 연출
    enum class EInfoRevealPhase : uint8
    {
        Waiting,
        Line,
        Box,
        Info,
        Complete
    };
    EInfoRevealPhase InfoRevealPhase = EInfoRevealPhase::Waiting; // 최초 패널 연출 단계
    float InfoRevealElapsed = 0.0f; // 현재 패널 연출 단계의 경과 시간
    float InfoLineProgress = 0.0f; // 최초 가장자리 선의 그리기 비율
    // Target / Player / 추가 회피 바운드
    FBox2D ScreenBounds = FBox2D(ForceInit); // 현재 전체/장갑 마커의 HUD 로컬 바운드
    FBox2D PlayerScreenBounds = FBox2D(ForceInit); // 로컬 플레이어의 HUD 로컬 회피 바운드
    TArray<FBox2D> ExtraAvoidanceBounds; // 외부 위젯 및 앞서 예약한 정보 패널 높이 구간
    TArray<FBox2D> ExtraActorAvoidanceBounds; // 등록 Actor의 HUD 로컬 바운드
    // --- 배치 후보 검사도 같은 작업 배열을 재사용하여 매 프레임 할당을 피한다.
    TArray<FBox2D> PlacementObstacleScratch;
    TArray<FBox2D> ImmediateObstacleScratch;
    // 회피 대상은 약한 참조로 보관하며 락온 대상 변경 시에도 등록을 유지한다.
    UPROPERTY(Transient)
    TArray<TWeakObjectPtr<AActor>> AvoidanceActors; // 사용자가 등록한 Actor의 약한 참조
    UPROPERTY(Transient)
    TArray<TWeakObjectPtr<UWidget>> AvoidanceWidgets; // 사용자가 등록한 Widget의 약한 참조
    // --- 소유 컴포넌트 집합이 바뀔 때만 메시 목록을 재수집한다. 숨김·등록·bounds는 매번 읽는다.
    struct FActorMeshCache
    {
        TArray<TWeakObjectPtr<UActorComponent>> Components;
        TArray<TWeakObjectPtr<UMeshComponent>> Meshes;
    };
    TMap<TWeakObjectPtr<AActor>, FActorMeshCache> AvoidanceMeshCaches;
    TWeakObjectPtr<AActor> BoundsCachedPawn;
    FBox GetVisibleActorBounds(AActor* Actor);

    // --- 같은 프레임·플레이어·Geometry의 투영 결과와 화면 변환 정보를 아머와 공유한다.
    mutable TMap<FBox, FBox2D> BoundsProjectionCache[2];
    mutable uint64 BoundsProjectionFrame = MAX_uint64;
    mutable TWeakObjectPtr<APlayerController> BoundsProjectionPlayer;
    mutable FGeometry BoundsProjectionGeometry;
    mutable FVector2D BoundsViewportSize = FVector2D::ZeroVector; // 투영 픽셀 기준 뷰포트 크기
    // 위젯 위치 및 개체별 회피 타이머
    bool bHasInfoPosition = false; // 현재 패널 위치의 초기화 여부
    float MonsterAvoidanceElapsed = 0.0f; // 몬스터 외곽 영역 연속 접촉 시간
    float PlayerAvoidanceElapsed = 0.0f; // 플레이어 외곽 영역 연속 접촉 시간
    bool bAvoidanceMoving = false; // 외곽을 완전히 벗어날 때까지 회피를 이어가는 상태
    bool bInfoFallback = false; // 중앙 상단 대체 HUD 사용 여부
    bool bHealthAtScreenTop = false; // 원래 패널 위치가 상단 15%에 진입한 임시 고정 상태
    bool bHealthReturning = false; // 원래 배치로 복귀하는 동안 보간을 유지한다
    float HealthTopHoldElapsed = -1.0f; // 도착 후 유지 시간. 음수이면 아직 중앙 상단으로 이동 중
    FVector2D InfoPositionRatio = FVector2D::ZeroVector; // HUD 크기에 대한 현재 패널 위치 비율
    // HUD가 숨겨져도 토글 입력을 유지하며 NativeDestruct에서 입력 스택을 해제한다.
    UPROPERTY(Transient)
    TObjectPtr<UEnhancedInputComponent> ToggleInputComponent; // HUD 토글 전용 로컬 입력 컴포넌트
    TWeakObjectPtr<APlayerController> ToggleInputPlayer; // 입력 스택 등록에 사용한 플레이어의 약한 참조
    // TargetVM은 숨김 연출이 끝날 때까지 마지막 표시 데이터를 유지하도록 강참조한다.
    UPROPERTY(Transient)
    TObjectPtr<UTerTargetInfoViewModel> TargetViewModel;

    FGameplayMessageListenerHandle TargetChangedListener;
    FGameplayMessageListenerHandle BossEncounterListener;
};
