#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIUserWidget.h"
#include "Styling/SlateBrush.h"
#include "TerTargetInfoWidget.generated.h"

class UTerTargetInfoComponent;
class UProgressBar;
class UTextBlock;
class UInputAction;
class UEnhancedInputComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UCurveFloat;

// --- 한 행의 원문과 시작 순서. HUD와 장갑 이름이 같은 복원 시간을 공유한다.
USTRUCT()
struct FTerTargetTextLine
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> Widget;

    UPROPERTY(Transient)
    FText FinalText;

    int32 Row = 0;
    bool bMarkerText = false;
    int32 RevealSeed = 0;
};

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
enum class ETerTargetMarkerPhase : uint8
{
    None,
    Dot,
    Circle,
    RoundedSquare,
    Square,
    Hold,
    Shrink,
    Settled
};

/** HUD entry point; target acquisition and camera control belong to the lock-on system. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerTargetInfoWidget : public UTerUIUserWidget
{
    GENERATED_BODY()

public:
    UTerTargetInfoWidget(const FObjectInitializer& ObjectInitializer);

    // BP 참조 가능: 대상 제어와 전체 HUD 설정
    // ---------------- 함수 ----------------
    // Target
    /** BP: Assign the target's info component; nullptr clears the current target. */
    UFUNCTION(BlueprintCallable, Category = "Target Info|Target|Control")
    void SetLockOnTarget(UTerTargetInfoComponent* NewTarget);

    UFUNCTION(BlueprintCallable, Category = "Target Info|Target|Control")
    void ClearLockOnTarget();

    UFUNCTION(BlueprintPure, Category = "Target Info|Target|Control")
    UTerTargetInfoComponent* GetLockOnTarget() const;

    UFUNCTION(BlueprintPure, Category = "Target Info|Target|Bounds")
    bool GetTargetScreenBounds(FVector2D& Min, FVector2D& Max) const;

    // Widget
    /** BP: Register an actor's visible mesh bounds. Hidden actors stay registered but are skipped. */
    UFUNCTION(BlueprintCallable, Category = "Target Info|Widget|Avoidance")
    void RegisterAvoidanceActor(AActor* Actor);

    UFUNCTION(BlueprintCallable, Category = "Target Info|Widget|Avoidance")
    void UnregisterAvoidanceActor(AActor* Actor);

    /** BP: Register the actual panel to avoid, rather than a full-screen WBP root. */
    UFUNCTION(BlueprintCallable, Category = "Target Info|Widget|Avoidance")
    void RegisterAvoidanceWidget(UWidget* Widget);

    UFUNCTION(BlueprintCallable, Category = "Target Info|Widget|Avoidance")
    void UnregisterAvoidanceWidget(UWidget* Widget);

    /** BP: Clear extra avoidance targets; monster and player protection stays enabled. */
    UFUNCTION(BlueprintCallable, Category = "Target Info|Widget|Avoidance")
    void ClearAvoidanceTargets();

    UFUNCTION(BlueprintCallable, Category = "Target Info|Widget|Visibility")
    void SetTargetInfoEnabled(bool bEnabled);

    UFUNCTION(BlueprintCallable, Category = "Target Info|Widget|Visibility")
    void ToggleTargetInfo();

    /** BP: Change both target and armor styles through the single owning TargetInfo HUD. */
    UFUNCTION(BlueprintCallable, Category = "Target Info|Widget|Materials")
    void SetInfoMaterials(UMaterialInterface* TargetMarker, UMaterialInterface* TargetLeader,
        UMaterialInterface* ArmorMarker, UMaterialInterface* ArmorLeader);

    // ---------------- 속성 ----------------
    // Widget
    /** BP: Action already mapped by the player IMC. Started toggles this HUD once per press. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Widget|Input",
        meta = (DisplayName = "Toggle Input Action",
            ToolTip = "플레이어 IMC에 연결된 액션. Started에서 전체 HUD를 토글합니다."))
    TObjectPtr<UInputAction> ToggleInputAction;

    /** BP: Start hidden so the first Tab press reveals the HUD. Hiding keeps target/input alive. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target Info|Widget|Visibility",
        meta = (DisplayName = "HUD Enabled", ToolTip = "전체 적과 장갑 HUD의 초기 표시 여부입니다."))
    bool bTargetInfoEnabled = false;

    /** BP: Screen pixel clearance from the local player's visible mesh bounds. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Avoidance",
        meta = (ClampMin = "0",
            DisplayName = "Player Bounds Gap",
            ToolTip = "플레이어 메시 바운드와의 회피 간격(px)."))
    float PlayerBoundsGap = 4.0f;

    /** BP: Screen pixel clearance from registered widgets and earlier information panels. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Avoidance",
        meta = (ClampMin = "0",
            DisplayName = "Widget Gap",
            ToolTip = "등록 위젯 및 다른 정보 패널과의 회피 간격(px)."))
    float WidgetGap = 8.0f;

    /** BP: Center-scaled bounds that trigger avoidance without waiting. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Avoidance",
        meta = (ClampMin = "0", ClampMax = "1", DisplayName = "Immediate Avoidance Ratio",
            ToolTip = "중심 기준 가로·세로 비율. 이 영역과 겹치면 대기 없이 보간 회피합니다."))
    float ImmediateAvoidanceRatio = 0.8f;

    /** BP: Outer delayed region, expanded by each entity's bounds gap. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Avoidance",
        meta = (ClampMin = "1", DisplayName = "Delayed Avoidance Ratio",
            ToolTip = "지연 영역의 중심 기준 크기 비율. 원래 바운드보다 작아지지 않습니다."))
    float DelayedAvoidanceRatio = 1.0f;

    /** BP: Continuous overlap time before leaving the outer avoidance region. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Avoidance",
        meta = (ClampMin = "0", Units = "s", DisplayName = "Avoidance Delay",
            ToolTip = "바깥 영역에 연속 진입한 뒤 회피할 시간. 벗어나면 초기화됩니다."))
    float AvoidanceDelay = 1.0f;

    /** BP: Horizontal screen pixel distance limit. Only the excess is compensated. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Layout",
        meta = (ClampMin = "0",
            DisplayName = "Maximum Follow Distance",
            ToolTip = "최대 수평 거리(px). 초과분만 이동합니다."))
    float InfoFollowDistance = 200.0f;

    /** BP: Panel movement interpolation speed. Values below 0.1 are clamped at runtime. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Layout",
        meta = (ClampMin = "0.1",
            DisplayName = "Movement Interpolation Speed",
            ToolTip = "전체 정보 및 장갑 패널 이동의 보간 속도. 최소 0.1입니다."))
    float InfoFollowSpeed = 10.0f;

    /** BP: Upper screen safety margin; the panel follows the target until this boundary. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Screen",
        meta = (ClampMin = "0", ClampMax = "0.45",
            DisplayName = "Top Excluded Ratio",
            ToolTip = "일반 패널 배치를 제외할 화면 상단 비율. 중앙 대체 HUD는 예외입니다."))
    float TopExcludedRatio = 0.25f;

    /** BP: Lower screen safety margin; the panel follows the target until this boundary. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Screen",
        meta = (ClampMin = "0", ClampMax = "0.45",
            DisplayName = "Bottom Excluded Ratio",
            ToolTip = "일반 패널 배치를 제외할 화면 하단 비율입니다."))
    float BottomExcludedRatio = 0.25f;

    /** BP: First panel edge line color when no leader material exists. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Style",
        meta = (DisplayName = "Fallback Panel Line Color",
            ToolTip = "리드라인이 없을 때 패널 가장자리 선에 사용할 색상. 마커/리드라인 색은 머티리얼에서 설정합니다."))
    FLinearColor MarkerColor = FLinearColor(0.1f, 0.8f, 1.0f);

    /** BP: Marker line thickness in screen pixels, independent of viewport DPI. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Style",
        meta = (ClampMin = "0.1",
            DisplayName = "Shared Line Thickness",
            ToolTip = "마커 및 리드라인의 공통 두께(px). DPI를 반영합니다."))
    float MarkerThickness = 2.0f;

    /** BP: Seconds per dot/circle/rounded square/square transition; zero skips transitions. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite,
        Category = "Target Info|Widget|Animation|Marker",
        meta = (ClampMin = "0",
            Units = "s",
            DisplayName = "Marker Stage Duration",
            ToolTip = "점/원/둥근 네모/네모 시작 단계별 시간(초). 0은 단계를 건너뜁니다."))
    float MarkerStageDuration = 0.15f;

    /** BP: Seconds to keep the completed square before shrinking. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite,
        Category = "Target Info|Widget|Animation|Marker",
        meta = (ClampMin = "0",
            Units = "s",
            DisplayName = "Marker Hold Duration",
            ToolTip = "전체 네모 완성 후 점으로 축소하기 전 유지 시간(초)."))
    float MarkerHoldDuration = 2.0f;

    /** BP: Total seconds for square -> rounded square -> circle -> dot. Info stays visible. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite,
        Category = "Target Info|Widget|Animation|Marker",
        meta = (ClampMin = "0",
            Units = "s",
            DisplayName = "Marker Shrink Duration",
            ToolTip = "전체 적과 장갑이 동시에 축소되는 시간(초)."))
    float MarkerShrinkDuration = 0.25f;

    /** BP: Normalized time/progress (0..1) for each intro transition. Unassigned uses linear time. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite,
        Category = "Target Info|Widget|Animation|Marker",
        meta = (DisplayName = "Marker Transition Curve",
            ToolTip = "시작 변형 커브. X=정규화 시간, Y=진행률(0~1). 미지정은 선형입니다."))
    TObjectPtr<UCurveFloat> MarkerTransitionCurve;

    /** BP: Normalized time/progress (0..1) for the complete reverse sequence. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite,
        Category = "Target Info|Widget|Animation|Marker",
        meta = (DisplayName = "Marker Shrink Curve", ToolTip = "동시 축소 커브. X=정규화 시간, Y=진행률(0~1)."))
    TObjectPtr<UCurveFloat> MarkerShrinkCurve;

    /** BP: Seconds for two blinks when showing or hiding the line. Zero switches immediately. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite,
        Category = "Target Info|Widget|Animation|Leader",
        meta = (ClampMin = "0",
            Units = "s",
            DisplayName = "Leader Blink Duration",
            ToolTip = "리드라인 표시/숨김의 블링크 시간(초)."))
    float LeaderBlinkDuration = 0.3f;

    /** BP: Speed for sliding the connection between panel corners and edges. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Animation|Leader",
        meta = (ClampMin = "0.1", DisplayName = "Leader Connection Interp Speed",
            ToolTip = "리드라인 연결점 보간 속도. 좌우 모서리와 상하 연결 변경에 적용합니다."))
    float LeaderConnectionInterpSpeed = 12.0f;

    /** BP: Maximum random offset for each armor's Tab visibility transition. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Animation|Leader",
        meta = (ClampMin = "0", Units = "s", DisplayName = "Toggle Blink Timing Variation",
            ToolTip = "Tab 표시/숨김 시 장갑별 무작위 시간차의 최댓값(초). 0이면 동시에 전환합니다."))
    float ToggleBlinkTimingVariation = 0.06f;

    /** BP: First reveal's edge line drawing time after the leader finishes blinking. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Animation|Info",
        meta = (ClampMin = "0",
            Units = "s",
            DisplayName = "Info Edge Line Duration",
            ToolTip = "최초 패널 연결 가장자리의 선 그리기 시간(초). 리드라인 블링크 후 시작합니다."))
    float InfoLineDuration = 0.08f;

    /** BP: First reveal's box expansion time from the selected connection edge. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Animation|Info",
        meta = (ClampMin = "0",
            Units = "s",
            DisplayName = "Info Box Expand Duration",
            ToolTip = "최초 패널이 연결 가장자리에서 위/아래로 확장되는 시간(초)."))
    float InfoBoxDuration = 0.08f;

    /** BP: First reveal's information blink time. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Animation|Info",
        meta = (ClampMin = "0",
            Units = "s",
            DisplayName = "Info Content Blink Duration",
            ToolTip = "최초 이름과 체력 내용의 블링크 시간(초)."))
    float InfoBlinkDuration = 0.13f;

    // --- BP: 한 행의 무작위 문자가 원문으로 복원되는 시간. 0이면 즉시 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Animation|Text",
        meta = (ClampMin = "0", Units = "s"))
    float TextRevealDuration = 0.6f;

    // --- BP: 앞 행 완료와 무관한 행별 시작 간격. 복원 시간보다 작으면 연출이 겹친다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Animation|Text",
        meta = (ClampMin = "0", Units = "s"))
    float TextRowStartInterval = 0.2f;

    // --- BP: 무작위 문자를 교체할 주기. 최종 원문과 실시간 데이터는 별도로 갱신한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Animation|Text",
        meta = (ClampMin = "0.01", Units = "s"))
    float TextShuffleInterval = 0.035f;

    // --- BP: 복원 중 사용할 문자 목록. 비어 있으면 물음표를 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Animation|Text")
    FString TextScrambleCharacters = TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789%$^&#?");

    // --- BP: 네모 옆 3행 정보의 WBP. 글꼴·색·간격·배치는 해당 WBP Designer에서 편집한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Widget|Text")
    TSubclassOf<UUserWidget> MarkerInfoWidgetClass;

    // --- BP: 네모 오른쪽 가장자리와 임시 정보 사이의 간격. HUD 로컬 좌표 기준이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Widget|Animation|Text",
        meta = (ClampMin = "0"))
    float MarkerInfoGap = 6.0f;

    // Target
    /** BP: Screen pixel clearance from monster bounds and registered avoidance actors. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Target",
        meta = (ClampMin = "0",
            DisplayName = "Monster Bounds Gap",
            ToolTip = "몬스터 및 등록 Actor 바운드와의 간격(px). 기존 InfoGap 값입니다."))
    float InfoGap = 24.0f;

    /** BP: Whole-target marker material. Runtime changes use Set Info Materials. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target Info|Target",
        meta = (DisplayName = "Target Marker Material",
            ToolTip = "전체 적 마커 UI 머티리얼. 런타임 변경은 Set Info Materials를 사용합니다."))
    TObjectPtr<UMaterialInterface> MarkerMaterial;

    /** BP: UI material for the complete diagonal/elbow/horizontal leader path. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target Info|Target",
        meta = (DisplayName = "Target Leader Material", ToolTip = "전체 적 리드라인 UI 머티리얼입니다."))
    TObjectPtr<UMaterialInterface> LeaderMaterial;

    /** BP: Above connects the bottom edge; below connects the top edge. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Target|Layout",
        meta = (DisplayName = "Target Widget Line Placement",
            ToolTip = "전체 정보 위젯을 가로 리드라인 위/아래에 배치합니다. 위=하단 연결, 아래=상단 연결."))
    ETerInfoLinePlacement TargetWidgetLinePlacement = ETerInfoLinePlacement::BelowLine;

    // Armor
    /** BP: Independent line placement for all armor widgets owned by this HUD. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Layout",
        meta = (DisplayName = "Armor Widget Line Placement",
            ToolTip = "장갑 위젯의 리드라인 위/아래 배치. TargetInfo 설정과 독립적으로 적용합니다."))
    ETerInfoLinePlacement ArmorWidgetLinePlacement = ETerInfoLinePlacement::BelowLine;

    /** BP: Select armor line angles; panel placement uses the same avoidance rules. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor|Layout",
        meta = (DisplayName = "Armor Leader Angle Mode",
            ToolTip = "기존 대각선 또는 전체 타겟 중심→장갑 점 방향. 위젯 배치 규칙은 동일합니다."))
    ETerLeaderAngleMode ArmorLeaderAngleMode = ETerLeaderAngleMode::InfoToMarkerDirection;

    /** BP: Armor marker override controlled by this HUD. Empty shares the target material. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target Info|Armor",
        meta = (DisplayName = "Armor Marker Material",
            ToolTip = "장갑 마커 UI 머티리얼. 미지정은 전체 적 마커를 공유합니다."))
    TObjectPtr<UMaterialInterface> ArmorMarkerMaterial;

    /** BP: Armor leader override controlled by this HUD. Empty shares the target material. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target Info|Armor",
        meta = (DisplayName = "Armor Leader Material",
            ToolTip = "장갑 리드라인 UI 머티리얼. 미지정은 전체 적 리드라인을 공유합니다."))
    TObjectPtr<UMaterialInterface> ArmorLeaderMaterial;

    /** BP: Optional armor panel design. Empty reuses this HUD's WBP design without input binding. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Target Info|Armor",
        meta = (DisplayName = "Armor Widget Class",
            ToolTip = "장갑 정보 WBP 클래스. 미지정은 전체 HUD WBP를 재사용합니다."))
    TSubclassOf<UTerTargetInfoWidget> ArmorWidgetClass;

    /** BP: Seconds between armor intros after the whole target's square completes. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target Info|Armor",
        meta = (ClampMin = "0",
            Units = "s",
            DisplayName = "Armor Reveal Interval",
            ToolTip = "전체 마커 완성 후 장갑 시작 연출 간격(초). 축소는 전체 마커와 동기화합니다."))
    float ArmorRevealInterval = 0.12f;

    // ---------------- 읽기 전용 상태 ----------------
    // BP에서 확인할 수 있지만 직접 변경하지 않는 실행 상태

    UPROPERTY(Transient, BlueprintReadOnly, Category = "Target Info|Widget|State",
        meta = (DisplayName = "Info Kind", ToolTip = "현재 위젯이 전체 적인지 장갑인지 나타내는 읽기 전용 상태입니다."))
    ETerTargetInfoKind InfoKind = ETerTargetInfoKind::WholeTarget;

    /** BP: Armor List entry displayed by this widget; -1 means the whole target. */
    UPROPERTY(Transient, BlueprintReadOnly, Category = "Target Info|Armor|State",
        meta = (ToolTip = "이 위젯의 Armor List 인덱스. -1은 전체 타겟 정보입니다."))
    int32 ArmorIndex = INDEX_NONE;

    UPROPERTY(Transient, BlueprintReadOnly, Category = "Target Info|Widget|State",
        meta = (DisplayName = "Marker Phase", ToolTip = "현재 마커 연출 단계입니다."))
    ETerTargetMarkerPhase MarkerPhase = ETerTargetMarkerPhase::None;

protected:
    // ---------------- 함수 ----------------
    // Widget 생명주기
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
        const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

    // ---------------- 속성 ----------------
    // WBP 컨트롤 바인딩
    /** BP Designer: Information container directly inside the full-screen Canvas or Overlay. */
    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional,
            DisplayName = "Info Panel",
            ToolTip = "전체 화면 Canvas/Overlay의 직접 자식 정보 컨테이너. 없으면 InfoContent를 사용합니다."),
            Category = "Target Info|Widget|Bindings")
    TObjectPtr<UWidget> InfoPanel;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional,
            DisplayName = "Target Name",
            ToolTip = "정보 원천의 이름을 표시할 TextBlock입니다."),
            Category = "Target Info|Widget|Bindings")
    TObjectPtr<UTextBlock> TargetName;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional,
            DisplayName = "Target Health",
            ToolTip = "정보 원천의 체력 비율을 표시할 ProgressBar입니다."),
            Category = "Target Info|Widget|Bindings")
    TObjectPtr<UProgressBar> TargetHealth;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional,
            DisplayName = "Target Health Text",
            ToolTip = "현재 체력과 최대 체력을 표시할 TextBlock입니다."),
            Category = "Target Info|Widget|Bindings")
    TObjectPtr<UTextBlock> TargetHealthText;

    // --- 선택한 WBP의 런타임 인스턴스. 네모 위치와 생성·소멸 타이밍을 따라간다.
    UPROPERTY(Transient, BlueprintReadOnly,
        Category = "Target Info|Widget|Bindings")
    TObjectPtr<UWidget> MarkerInfoPanel;

    // --- 선택한 WBP의 MarkerNameText. Designer에서 이름을 유지해야 데이터가 연결된다.
    UPROPERTY(Transient, BlueprintReadOnly,
        Category = "Target Info|Widget|Bindings")
    TObjectPtr<UTextBlock> MarkerNameText;

    // --- 선택한 WBP의 TargetShieldText. S/H/W 쉴드 합계를 표시한다.
    UPROPERTY(Transient, BlueprintReadOnly,
        Category = "Target Info|Widget|Bindings")
    TObjectPtr<UTextBlock> TargetShieldText;

    // --- 선택한 WBP의 TargetDistanceText. 플레이어 Pawn과 적 Actor 간 미터 거리를 표시한다.
    UPROPERTY(Transient, BlueprintReadOnly,
        Category = "Target Info|Widget|Bindings")
    TObjectPtr<UTextBlock> TargetDistanceText;

    // --- 장갑 ViewModel도 직접 SetText 대신 원문만 전달하여 복원 연출을 유지한다.
    void SetInfoText(UTextBlock* Text, const FText& FinalText, int32 Row,
        bool bMarkerText = false);

    /** 현재 정보 갱신. Armor 전용 View는 ViewModel로 데이터를 반영한다. */
    UFUNCTION()
    virtual void HandleInfoChanged();

    // Widget 변경 이벤트
    /** BP: Refresh the information layout; nullptr means hide/clear all target information. */
    UFUNCTION(BlueprintImplementableEvent, Category = "Target Info|Widget|Events")
    void OnTargetInfoChanged(UTerTargetInfoComponent* Target);

private:
    friend class FTerTargetTextRevealTest;

    // --- 리드라인 패널과 독립된 임시 정보 위젯을 네모의 생성·소멸 단계에 맞춘다.
    void CreateTargetInfoRows();
    void UpdateMarkerInfo();
    void RefreshTargetInfoRows();
    void UpdateTextReveal(float DeltaTime);
    void ResetTextReveal();
    static FText MakeShieldSummary(const UTerTargetInfoComponent* Target);
    static FString MakeScrambledText(const FString& Text, float Progress,
        const FString& Characters, int32 RevealSeed = 0);

    UPROPERTY(Transient)
    TArray<FTerTargetTextLine> TextLines;
    float TextRevealElapsed = 0.0f;
    int32 LastTextShuffleStep = INDEX_NONE;
    bool bTextRevealStarted = false;
    float MarkerTextElapsed = 0.0f;
    int32 LastMarkerTextShuffleStep = INDEX_NONE;
    bool bMarkerTextStarted = false;

    // ---------------- 함수 ----------------
    // Target / Armor 정보 갱신
    /** 장갑 목록 변경 시 기존 자식 위젯을 정리한다. */
    UFUNCTION()
    void HandleArmorListChanged();

    // Widget 프레임 갱신 / Armor 자식 관리
    /** 전체 HUD 한 프레임의 바운드·배치·연출 순서를 실행한다. */
    void UpdateDisplay(const FGeometry& Geometry, float DeltaTime);
    /** 장갑 인덱스별 위젯과 최초 연출 설정을 생성한다. */
    void CreateArmorWidgets(UTerTargetInfoComponent* Target);
    /** 장갑 우선순위를 정렬하고 높이 구간을 예약하며 갱신한다. */
    void UpdateArmorWidgets(const FGeometry& Geometry, float DeltaTime);
    /** 자식 위젯의 구독을 해제하고 화면에서 제거한다. */
    void ClearArmorWidgets();

    // 바운드: 월드 투영 / 플레이어 / 등록 회피 대상
    /** 현재 정보 바운드를 투영하고 부모 또는 로컬 회피 영역을 연결한다. */
    void UpdateScreenBounds(const FGeometry& Geometry);
    /** 월드 AABB의 8개 모서리를 HUD 로컬 좌표로 투영한다. */
    FBox2D ProjectWorldBounds(const FBox& Bounds, const FGeometry& Geometry,
        bool bAllowPartial) const;
    /** 로컬 플레이어의 가시 메시만 회피 바운드로 모은다. */
    void UpdatePlayerScreenBounds(const FGeometry& Geometry);
    /** 등록 Actor·Widget 중 현재 보이는 회피 영역을 수집한다. */
    void UpdateExtraAvoidanceBounds(const FGeometry& Geometry);

    // 배치: 회피 시간 / 경유점 / 일반 및 대체 위치
    /** 일반 위치 후보를 선정하고 수평 보정·회피·이동 보간을 적용한다. */
    void UpdateInfoPlacement(const FGeometry& Geometry, float DeltaTime);
    /** 개체별 연속 접촉 시간을 갱신하고 외곽 회피 대기를 판정한다. */
    bool ShouldWaitForAvoidance(const FBox2D& PanelBounds, const FBox2D& MonsterAvoidBounds,
        const FBox2D& PlayerAvoidBounds, const TArray<FBox2D>& ImmediateObstacles,
        bool bOutsideSafeArea, float DeltaTime);
    /** 패널 또는 이동 영역이 장애물과 겹치지 않는지 검사한다. */
    static bool IsPlacementAreaClear(const FBox2D& Area, const TArray<FBox2D>& Obstacles);
    /** 직선 이동이 막히면 화면 안의 안전한 모서리 경유점을 찾는다. */
    FVector2D FindInfoMovementWaypoint(const FVector2D& PreviousPosition, const FVector2D& Goal,
        const FVector2D& PanelSize, const FVector2D& HUDSize,
        const TArray<FBox2D>& Obstacles) const;
    /** 일반 배치가 불가능한 전체 TargetInfo를 중앙 상단으로 보간한다. */
    void UpdateFallbackInfoPlacement(const FGeometry& Geometry, float DeltaTime);
    /** Canvas와 Overlay의 정보 패널 위치를 같은 기준으로 반영한다. */
    void SetInfoPanelPosition(FVector2D Position);

    // 연출: 머티리얼 / 토글 / 마커 / 정보 패널
    /** 현재 머티리얼 설정으로 MID와 Slate 브러시를 갱신한다. */
    void RefreshMaterials();
    /** Tab 표시/숨김 시간차와 블링크를 처리한다. */
    void UpdateToggleAnimation(float DeltaTime);
    /** 최초 또는 재표시 상태에 맞춰 연출 시계를 초기화한다. */
    void ResetMarkerAnimation();
    /** 커브·부모 축소 시계로 마커 모양과 크기를 갱신한다. */
    void UpdateMarker(const FGeometry& Geometry, float DeltaTime);
    /** 선→박스→내용의 최초 패널 연출을 진행한다. */
    void UpdateInfoReveal(float DeltaTime);
    /** 최소 두께를 반영한 공통 선 두께를 반환한다. */
    float GetLineThickness() const;
    /** 리드라인·내용·토글이 공유하는 블링크 강도를 반환한다. */
    static float GetBlinkPulse(float Progress);

    // 리드라인: 연결 모서리 / 방향 / 점 계산
    /** 연결점을 계산하고 표시 각도·블링크·머티리얼을 갱신한다. */
    void UpdateLeader(const FGeometry& Geometry, float DeltaTime);
    /** 전체/장갑에 맞는 위젯 상하 연결 설정을 반환한다. */
    ETerInfoLinePlacement GetInfoLinePlacement() const;
    /** 전체 타겟 중심에서 장갑 점으로 향하는 절댓값 방향을 반환한다. */
    FVector2D GetArmorLeaderDirection() const;
    /** 시작·꺾임·끝·위젯 연결점을 계산하고 연결 변경을 보간한다. */
    void GetLeaderPoints(const FGeometry& Geometry, float DeltaTime, FVector2D& Start,
        FVector2D& Elbow, FVector2D& End, FVector2D& Connection);

    // ---------------- 속성 ----------------
    // Armor: 자식 위젯 / 순차 시작 상태
    UPROPERTY(Transient)
    TArray<TObjectPtr<UTerTargetInfoWidget>> ArmorWidgets; // 인덱스로 전체 TargetInfo를 공유하는 장갑 UI 목록
    TWeakObjectPtr<UTerTargetInfoWidget> ParentHUD; // 장갑 UI를 관리하는 전체 HUD의 약한 참조
    FBox TargetWorldBounds = FBox(ForceInit); // 장갑 높이 정렬에 사용하는 실제 월드 바운드
    bool bArmorWidgetsCreated = false; // 목록의 최초 생성 완료 여부
    bool bArmorIntroEnabled = false; // 이번 대상에서 장갑 시작 연출을 사용할지 여부
    float ArmorRevealElapsed = 0.0f; // 전체 마커 완성 이후 경과 시간
    float ArmorStartDelay = 0.0f; // 이 장갑 항목의 시작 시간차
    // Widget: 런타임 머티리얼 / 그리기 데이터
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> MarkerMID; // 전체 또는 장갑의 마커 동적 머티리얼
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> LeaderMID; // 전체 또는 장갑의 리드라인 동적 머티리얼
    FSlateBrush LeaderBrush; // 리드라인을 Slate로 그리는 브러시
    // 리드라인 연결 위치 및 기울기 보간
    FBox2D LeaderBounds = FBox2D(ForceInit); // 리드라인 브러시의 화면 영역
    bool bLeaderConnectionInitialized = false; // 연결점 보간의 초기화 여부
    double LeaderConnectionRatio = 0.0; // 좌우 연결 모서리의 보간 비율
    double LeaderConnectionVerticalRatio = 0.0; // 상하 연결 가장자리의 보간 비율
    bool bLeaderAngleInitialized = false; // 방향 기반 기울기 보간의 초기화 여부
    double LeaderDiagonalRun = 0.0; // 보간 중인 대각선의 수평 길이
    FSlateBrush MarkerBrush; // 마커를 Slate로 그리는 브러시
    // 마커 및 리드라인 연출 상태
    // Only the first visible target plays the intro during this HUD instance's lifetime.
    bool bHasPlayedIntro = false; // 이 HUD의 최초 시작 연출 완료 여부
    float MarkerElapsed = 0.0f; // 현재 마커 단계의 경과 시간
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
    // Weak registrations never extend actor/widget lifetime and survive lock-on target changes.
    UPROPERTY(Transient)
    TArray<TWeakObjectPtr<AActor>> AvoidanceActors; // 사용자가 등록한 Actor의 약한 참조
    UPROPERTY(Transient)
    TArray<TWeakObjectPtr<UWidget>> AvoidanceWidgets; // 사용자가 등록한 Widget의 약한 참조
    // 위젯 위치 및 개체별 회피 타이머
    bool bHasInfoPosition = false; // 현재 패널 위치의 초기화 여부
    float MonsterAvoidanceElapsed = 0.0f; // 몬스터 외곽 영역 연속 접촉 시간
    float PlayerAvoidanceElapsed = 0.0f; // 플레이어 외곽 영역 연속 접촉 시간
    bool bAvoidanceMoving = false; // 외곽을 완전히 벗어날 때까지 회피를 이어가는 상태
    bool bInfoFallback = false; // 중앙 상단 대체 HUD 사용 여부
    FVector2D InfoPositionRatio = FVector2D::ZeroVector; // HUD 크기에 대한 현재 패널 위치 비율
    // Own input component stays on the local player's stack while the HUD is hidden.
    UPROPERTY(Transient)
    TObjectPtr<UEnhancedInputComponent> ToggleInputComponent; // HUD 토글 전용 로컬 입력 컴포넌트
    TWeakObjectPtr<APlayerController> ToggleInputPlayer; // 입력 스택 등록에 사용한 플레이어의 약한 참조
    // Target: 약한 참조로 대상의 수명을 연장하지 않음
    // Weak reference: displaying a target does not keep it alive.
    UPROPERTY(Transient)
    TWeakObjectPtr<UTerTargetInfoComponent> LockOnTarget; // 정보 구독 대상의 약한 참조
};
