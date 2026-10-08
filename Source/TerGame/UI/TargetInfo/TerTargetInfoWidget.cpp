#include "UI/TargetInfo/TerTargetInfoWidget.h"

#include "UI/TargetInfo/TerTargetInfoComponent.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "Components/MeshComponent.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Curves/CurveFloat.h"
#include "Internationalization/BreakIterator.h"
#include "EnhancedInputComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElementTypes.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"

// --- Widget 생명주기 ---------------------------------------------------------------------------------

UTerTargetInfoWidget::UTerTargetInfoWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> DefaultLeaderMaterial(
        TEXT("/Game/Ter/UI/Hud/TargetInfo/M_TargetInfoLeader.M_TargetInfoLeader"));
    LeaderMaterial = DefaultLeaderMaterial.Object;
}

void UTerTargetInfoWidget::UpdatePresentationEditConditions()
{
    // 구조체 내부 EditCondition은 외부 위젯의 MarkerAnimation을 직접 참조할 수 없다.
    const bool bUsesScale = MarkerAnimation == ETerTargetMarkerAnimation::Scale;
    TargetPresentation.bUsesScaleAnimation = bUsesScale;
    ArmorPresentation.bUsesScaleAnimation = bUsesScale;
}

void UTerTargetInfoWidget::PostInitProperties()
{
    Super::PostInitProperties();
    UpdatePresentationEditConditions();
}

void UTerTargetInfoWidget::PostLoad()
{
    Super::PostLoad();
    UpdatePresentationEditConditions();
}

#if WITH_EDITOR
void UTerTargetInfoWidget::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
    UpdatePresentationEditConditions();
    Super::PostEditChangeProperty(PropertyChangedEvent);
}
#endif

void UTerTargetInfoWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (!InfoPanel && WidgetTree)
    {
        // Designer의 InfoContent를 이동할 정보 패널로 사용한다.
        InfoPanel = WidgetTree->FindWidget(TEXT("InfoContent"));
    }
    CreateTargetInfoRows();
    RefreshMaterials();
    APlayerController* Player = GetOwningPlayer();
    if (!ParentHUD.IsValid() && !ToggleInputComponent && Player
        && Player->IsLocalController() && ToggleInputAction)
    {
        ToggleInputComponent = NewObject<UEnhancedInputComponent>(this);
        ToggleInputComponent->BindAction(ToggleInputAction, ETriggerEvent::Started,
            this, &ThisClass::ToggleTargetInfo);
        Player->PushInputComponent(ToggleInputComponent);
        ToggleInputPlayer = Player;
    }
    SetTargetInfoEnabled(bTargetInfoEnabled);
    if (UTerTargetInfoComponent* Target = GetLockOnTarget())
    {
        Target->OnInfoChanged.AddUniqueDynamic(this, &ThisClass::HandleInfoChanged);
        if (!ParentHUD.IsValid())
        {
            Target->OnArmorListChanged.AddUniqueDynamic(this, &ThisClass::HandleArmorListChanged);
        }
    }
    HandleInfoChanged();
}

void UTerTargetInfoWidget::NativeDestruct()
{
    TextLines.Reset();
    ClearArmorWidgets();
    if (APlayerController* Player = ToggleInputPlayer.Get())
    {
        Player->PopInputComponent(ToggleInputComponent);
    }
    ToggleInputComponent = nullptr;
    ToggleInputPlayer.Reset();
    if (UTerTargetInfoComponent* Target = GetLockOnTarget())
    {
        Target->OnInfoChanged.RemoveDynamic(this, &ThisClass::HandleInfoChanged);
        Target->OnArmorListChanged.RemoveDynamic(this, &ThisClass::HandleArmorListChanged);
    }
    Super::NativeDestruct();
}

void UTerTargetInfoWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (!ParentHUD.IsValid())
    {
        UpdateToggleAnimation(InDeltaTime);
        for (UTerTargetInfoWidget* Widget : ArmorWidgets)
        {
            if (IsValid(Widget)) Widget->UpdateToggleAnimation(InDeltaTime);
        }
        if (!bTargetInfoEnabled) return;
        UpdateDisplay(MyGeometry, InDeltaTime);
        UpdateArmorWidgets(MyGeometry, InDeltaTime);
    }
}

int32 UTerTargetInfoWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
    const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
    const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    const int32 LastLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect,
        OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
    if (!ScreenBounds.bIsValid || MarkerPhase == ETerTargetMarkerPhase::None) return LastLayer;
    const float Scale = FMath::Max(AllottedGeometry.Scale, UE_SMALL_NUMBER);
    const FVector2D MarkerPadding((GetLineThickness() + 2.0f) / Scale);
    if (MarkerMID && MarkerAnimation == ETerTargetMarkerAnimation::Scale)
    {
        FSlateDrawElement::MakeBox(OutDrawElements, LastLayer + 1,
            AllottedGeometry.ToPaintGeometry(ScreenBounds.GetSize() + MarkerPadding * 2.0,
                FSlateLayoutTransform(ScreenBounds.Min - MarkerPadding)),
            &MarkerBrush, ESlateDrawEffect::None, InWidgetStyle.GetColorAndOpacityTint());
    }
    if (MarkerAnimation == ETerTargetMarkerAnimation::CornerScan)
        PaintCornerScan(AllottedGeometry, OutDrawElements, LastLayer + 1,
            InWidgetStyle.GetColorAndOpacityTint());
    else
        PaintMarkerCorners(AllottedGeometry, OutDrawElements, LastLayer + 1,
            InWidgetStyle.GetColorAndOpacityTint());
    PaintInfoBorder(AllottedGeometry, OutDrawElements, LastLayer + 1,
        InWidgetStyle.GetColorAndOpacityTint());
    if (!IsHealthInfoFixed() && InfoPanel && InfoPanel->IsVisible() && InfoLineProgress > 0.0f)
    {
        const FVector2D Size = InfoPanel->GetDesiredSize();
        const FVector2D Min = InfoPositionRatio * AllottedGeometry.GetLocalSize();
        const double Thickness = GetLineThickness() / Scale;
        const double Width = Size.X * InfoLineProgress;
        const bool bFromLeft = Min.X + Size.X * 0.5 >= ScreenBounds.GetCenter().X;
        const FVector2D Position(Min.X + (bFromLeft ? 0.0 : Size.X - Width),
            Min.Y + (Size.Y - Thickness) * LeaderConnectionVerticalRatio);
        const FLinearColor LineColor = LeaderMID
            ? LeaderMID->K2_GetVectorParameterValue(TEXT("MarkerColor")) : MarkerColor;
        FSlateDrawElement::MakeBox(OutDrawElements, LastLayer + 1,
            AllottedGeometry.ToPaintGeometry(FVector2D(Width, Thickness),
                FSlateLayoutTransform(Position)), FCoreStyle::Get().GetBrush("WhiteBrush"),
            ESlateDrawEffect::None, LineColor * InWidgetStyle.GetColorAndOpacityTint());
    }
    if (!IsInfoAttached() && InfoPanel && InfoPanel->IsVisible()
        && IsLeaderReady()
        && LeaderAlpha > UE_SMALL_NUMBER && LeaderMID && LeaderBounds.bIsValid)
    {
        FLinearColor Tint = InWidgetStyle.GetColorAndOpacityTint();
        Tint.A *= LeaderAlpha;
        FSlateDrawElement::MakeBox(OutDrawElements, LastLayer + 1,
            AllottedGeometry.ToPaintGeometry(LeaderBounds.GetSize(),
                FSlateLayoutTransform(LeaderBounds.Min)),
            &LeaderBrush, ESlateDrawEffect::None, Tint);
    }
    return LastLayer + 1;
}

// --- 표시 설정 / 부착 상태 -------------------------------------------------------------------------------

void UTerTargetInfoWidget::SetTargetPresentation(FTerTargetInfoPresentation Settings)
{
    const bool bHadBorder = bWasInfoBorderAttached;
    TargetPresentation = Settings;
    UpdatePresentationEditConditions();
    bHasPlayedIntro = false;
    bHasInfoPosition = false;
    ResetMarkerAnimation();
    bWasInfoBorderAttached = bHadBorder;
}

void UTerTargetInfoWidget::SetMarkerAnimation(ETerTargetMarkerAnimation Animation,
    FTerTargetCornerScanSettings Settings)
{
    MarkerAnimation = Animation;
    UpdatePresentationEditConditions();
    CornerScan = Settings;
    bHasPlayedIntro = false;
    ArmorRevealElapsed = 0.0f;
    ResetMarkerAnimation();
}

void UTerTargetInfoWidget::SetArmorPresentation(FTerTargetInfoPresentation Settings)
{
    ArmorPresentation = Settings;
    UpdatePresentationEditConditions();
    if (InfoKind == ETerTargetInfoKind::Armor)
    {
        const bool bHadBorder = bWasInfoBorderAttached;
        bHasPlayedIntro = false;
        bHasInfoPosition = false;
        ResetMarkerAnimation();
        bWasInfoBorderAttached = bHadBorder;
    }
}

const FTerTargetInfoPresentation& UTerTargetInfoWidget::GetPresentation() const
{
    return InfoKind == ETerTargetInfoKind::Armor ? ArmorPresentation : TargetPresentation;
}

void UTerTargetInfoWidget::SetHealthBarPlacement(ETerTargetHealthPlacement Placement)
{
    HealthBarPlacement = Placement;
    bHasInfoPosition = false;
    bInfoDetached = false;
    AttachmentElapsed = 0.0f;
}

bool UTerTargetInfoWidget::IsHealthInfoFixed() const
{
    const FTerTargetInfoPresentation& Settings = GetPresentation();
    // 축소형 마크 박스는 상자가 있을 때 부착하고, Shrink부터 선택한 최종 배치로 전환한다.
    if (Settings.DisplayMode == ETerTargetInfoDisplayMode::MarkerBox
        && (Settings.MarkerEnd == ETerTargetMarkerEndMode::ShrinkToDot
            || MarkerAnimation == ETerTargetMarkerAnimation::CornerScan)
        && MarkerPhase < ETerTargetMarkerPhase::Shrink) return false;
    return !ParentHUD.IsValid() && InfoKind == ETerTargetInfoKind::WholeTarget
        && HealthBarPlacement != ETerTargetHealthPlacement::LeaderLine;
}

bool UTerTargetInfoWidget::IsInfoAttached() const
{
    const FTerTargetInfoPresentation& Settings = GetPresentation();
    if ((Settings.MarkerEnd == ETerTargetMarkerEndMode::ShrinkToDot
        || MarkerAnimation == ETerTargetMarkerAnimation::CornerScan)
        && MarkerPhase >= ETerTargetMarkerPhase::Shrink) return false;
    return Settings.DisplayMode == ETerTargetInfoDisplayMode::MarkerBox
        || (Settings.LeaderStart == ETerTargetLeaderStartMode::AttachedThenDetach
            && !bInfoDetached);
}

// --- Target 제어 / 정보 갱신 ---------------------------------------------------------------------------

void UTerTargetInfoWidget::SetLockOnTarget(UTerTargetInfoComponent* NewTarget)
{
    if (!IsValid(NewTarget))
    {
        NewTarget = nullptr;
    }
    UTerTargetInfoComponent* PreviousTarget = GetLockOnTarget();
    if (NewTarget && NewTarget == PreviousTarget) return;
    const UTerTargetInfoWidget* Parent = ParentHUD.Get();
    const bool bTargetChanged = NewTarget
        && ((PreviousTarget && PreviousTarget != NewTarget)
            || (Parent && Parent->bTargetChangeAnimation));
    ClearArmorWidgets();
    if (PreviousTarget)
    {
        PreviousTarget->OnInfoChanged.RemoveDynamic(this, &ThisClass::HandleInfoChanged);
        PreviousTarget->OnArmorListChanged.RemoveDynamic(this, &ThisClass::HandleArmorListChanged);
    }
    LockOnTarget = NewTarget;
    TextLines.Reset();
    if (!ParentHUD.IsValid())
    {
        ArmorIndex = INDEX_NONE;
    }
    InfoKind = ArmorIndex != INDEX_NONE
        ? ETerTargetInfoKind::Armor : ETerTargetInfoKind::WholeTarget;
    ScreenBounds.Init();
    TargetWorldBounds.Init();
    bHasInfoPosition = false;
    MonsterAvoidanceElapsed = 0.0f;
    PlayerAvoidanceElapsed = 0.0f;
    bAvoidanceMoving = false;
    bInfoFallback = false;
    if (NewTarget)
    {
        NewTarget->OnInfoChanged.AddUniqueDynamic(this, &ThisClass::HandleInfoChanged);
        if (!ParentHUD.IsValid())
        {
            NewTarget->OnArmorListChanged.AddUniqueDynamic(
                this, &ThisClass::HandleArmorListChanged);
        }
    }
    HandleInfoChanged();
    if (bTargetChanged) PlayTargetChangeAnimation();
    else PlayLockOnAnimation();
}

void UTerTargetInfoWidget::ClearLockOnTarget()
{
    SetLockOnTarget(nullptr);
}

UTerTargetInfoComponent* UTerTargetInfoWidget::GetLockOnTarget() const
{
    return LockOnTarget.Get();
}

bool UTerTargetInfoWidget::GetTargetScreenBounds(FVector2D& Min, FVector2D& Max) const
{
    Min = ScreenBounds.bIsValid ? ScreenBounds.Min : FVector2D::ZeroVector;
    Max = ScreenBounds.bIsValid ? ScreenBounds.Max : FVector2D::ZeroVector;
    return ScreenBounds.bIsValid;
}

void UTerTargetInfoWidget::HandleInfoChanged()
{
    UTerTargetInfoComponent* Target = GetLockOnTarget();
    const FTerTargetArmorBinding* Armor = Target && Target->ArmorBindings.IsValidIndex(ArmorIndex)
        ? &Target->ArmorBindings[ArmorIndex] : nullptr;
    const bool bValidInfo = Target && (ArmorIndex == INDEX_NONE || Armor);
    const FText Name = bValidInfo ? (Armor ? Armor->DisplayName : Target->DisplayName) : FText();
    const float CurrentHealth = bValidInfo && !Armor ? Target->Health : 0.0f;
    const float MaximumHealth = bValidInfo && !Armor ? Target->MaxHealth : 1.0f;
    if (TargetName)
    {
        SetInfoText(TargetName, Name, 0);
    }
    if (TargetHealth)
    {
        const float Percent = CurrentHealth / FMath::Max(1.0f, MaximumHealth);
        TargetHealth->SetPercent(FMath::Clamp(Percent, 0.0f, 1.0f));
    }
    if (TargetHealthText)
    {
        const FText Health = bValidInfo
            ? FText::Format(NSLOCTEXT("TerTargetInfo", "Health", "{0} / {1}"),
                FText::AsNumber(CurrentHealth), FText::AsNumber(MaximumHealth))
            : FText::GetEmpty();
        SetInfoText(TargetHealthText, Health, 1);
    }
    RefreshTargetInfoRows();
    if (InfoPanel)
    {
        InfoPanel->SetVisibility(ESlateVisibility::Hidden);
    }
    OnTargetInfoChanged(Target);
}

void UTerTargetInfoWidget::HandleArmorListChanged()
{
    // 아머 목록이 바뀌면 자식 위젯만 재생성하고 전체 타겟의 마커 시계는 유지한다.
    ClearArmorWidgets();
    HandleInfoChanged();
}

// --- Widget 설정 / 추가 회피 등록 ------------------------------------------------------------------------

void UTerTargetInfoWidget::SetTargetInfoEnabled(bool bEnabled)
{
    const bool bChanged = bEnabled != bTargetInfoEnabled;
    if (bEnabled && !bTargetInfoEnabled)
    {
        // 확대/축소는 최초 연출을 유지하고, Corner Scan은 활성화마다 처음부터 재생한다.
        const UTerTargetInfoWidget* Parent = ParentHUD.Get();
        if (Parent && Parent->bTargetChangeAnimation) PlayTargetChangeAnimation();
        else PlayLockOnAnimation();
        if (MarkerAnimation == ETerTargetMarkerAnimation::CornerScan)
        {
            ArmorRevealElapsed = 0.0f;
        }
    }
    bTargetInfoEnabled = bEnabled;
    if (bChanged)
    {
        const UTerTargetInfoWidget* Parent = ParentHUD.Get();
        ToggleDelay = Parent
            ? FMath::FRandRange(0.0f, FMath::Max(0.0f, ToggleBlinkTimingVariation)) : 0.0f;
        ToggleElapsed = 0.0f;
        ToggleStartOpacity = GetRenderOpacity();
        bToggleAnimating = true;
        SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        if (bEnabled)
        {
            SetRenderOpacity(ToggleDelay > 0.0f ? 0.0f : 1.0f);
        }
    }
    else if (!bToggleAnimating)
    {
        SetVisibility(bEnabled ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
    }
    for (UTerTargetInfoWidget* ArmorWidget : ArmorWidgets)
    {
        if (!IsValid(ArmorWidget)) continue;
        if (bEnabled)
        {
            if (bChanged) ArmorWidget->SetTargetInfoEnabled(false);
            continue;
        }
        ArmorWidget->SetTargetInfoEnabled(bEnabled);
    }
}

void UTerTargetInfoWidget::ToggleTargetInfo()
{
    SetTargetInfoEnabled(!bTargetInfoEnabled);
}

void UTerTargetInfoWidget::SetInfoMaterials(UMaterialInterface* TargetMarker,
    UMaterialInterface* TargetLeader, UMaterialInterface* ArmorMarker,
    UMaterialInterface* ArmorLeader)
{
    SetWidgetMaterials(TargetMarker, TargetLeader);
}

void UTerTargetInfoWidget::SetWidgetMaterials(UMaterialInterface* Marker,
    UMaterialInterface* Leader)
{
    MarkerMaterial = Marker;
    LeaderMaterial = Leader;
    RefreshMaterials();
}

void UTerTargetInfoWidget::RegisterAvoidanceActor(AActor* Actor)
{
    if (IsValid(Actor))
    {
        AvoidanceActors.AddUnique(Actor);
    }
}

void UTerTargetInfoWidget::UnregisterAvoidanceActor(AActor* Actor)
{
    AvoidanceActors.Remove(Actor);
}

void UTerTargetInfoWidget::RegisterAvoidanceWidget(UWidget* Widget)
{
    if (!IsValid(Widget)) return;
    // 자기 패널과 자식 위젯을 회피 대상으로 등록하지 않는다.
    for (UWidget* Parent = Widget; Parent; Parent = Parent->GetParent())
    {
        if (Parent == this || Parent == InfoPanel) return;
    }
    AvoidanceWidgets.AddUnique(Widget);
}

void UTerTargetInfoWidget::UnregisterAvoidanceWidget(UWidget* Widget)
{
    AvoidanceWidgets.Remove(Widget);
}

void UTerTargetInfoWidget::ClearAvoidanceTargets()
{
    AvoidanceActors.Reset();
    AvoidanceWidgets.Reset();
    ExtraAvoidanceBounds.Reset();
    ExtraActorAvoidanceBounds.Reset();
}

// --- 프레임 갱신 / Armor 자식 관리 ------------------------------------------------------------------------

void UTerTargetInfoWidget::UpdateDisplay(const FGeometry& Geometry, float DeltaTime)
{
    UpdateScreenBounds(Geometry);
    UpdateMarker(Geometry, DeltaTime);
    UpdateMarkerInfo(DeltaTime);
    UpdateInfoPlacement(Geometry, DeltaTime);
    UpdateLeader(Geometry, DeltaTime);
    UpdateInfoReveal(DeltaTime);
    UpdateTextReveal(DeltaTime);
}

void UTerTargetInfoWidget::CreateArmorWidgets(UTerTargetInfoComponent* Target)
{
    TArray<int32> ArmorIndices;
    for (int32 Index = 0; Index < Target->ArmorBindings.Num(); ++Index)
    {
        ArmorIndices.Add(Index);
    }
    // 시작 순서는 한 번 섞고, 화면 배치 우선순위는 프레임마다 별도로 정렬한다.
    for (int32 Index = ArmorIndices.Num() - 1; Index > 0; --Index)
    {
        ArmorIndices.Swap(Index, FMath::RandRange(0, Index));
    }
    float RandomDelay = 0.0f;
    for (int32 Index = 0; Index < ArmorIndices.Num(); ++Index)
    {
        UClass* PanelClass = ArmorWidgetClass
            ? ArmorWidgetClass.Get() : UTerArmorInfoWidget::StaticClass();
        UTerTargetInfoWidget* Widget = CreateWidget<UTerTargetInfoWidget>(
            GetOwningPlayer(), PanelClass);
        if (!Widget) continue;
        Widget->ParentHUD = this;
        Widget->ArmorIndex = ArmorIndices[Index];
        // 아머 WBP의 자체 기본값을 사용하며, 부모는 대상과 시작 순서만 연결한다.
        Widget->bHasPlayedIntro = false;
        const FVector2D Interval = Widget->CornerScan.ArmorInterval;
        const float IntervalMin = FMath::Max(0.0, FMath::Min(Interval.X, Interval.Y));
        const float IntervalMax = FMath::Max(double(IntervalMin),
            FMath::Max(Interval.X, Interval.Y));
        if (Index > 0)
        {
            RandomDelay += Widget->MarkerAnimation == ETerTargetMarkerAnimation::CornerScan
                ? FMath::FRandRange(IntervalMin, IntervalMax)
                : FMath::Max(0.0f, Widget->ArmorRevealInterval);
        }
        Widget->ArmorStartDelay = RandomDelay;
        Widget->SetLockOnTarget(Target);
        Widget->AddToPlayerScreen();
        Widget->SetTargetInfoEnabled(false);
        ArmorWidgets.Add(Widget);
    }
    bArmorWidgetsCreated = true;
}

void UTerTargetInfoWidget::UpdateArmorWidgets(const FGeometry& Geometry, float DeltaTime)
{
    UTerTargetInfoComponent* Target = GetLockOnTarget();
    if (!Target || InfoKind == ETerTargetInfoKind::Armor || !GetOwningPlayer())
    {
        ClearArmorWidgets();
        return;
    }
    if (!bArmorWidgetsCreated)
    {
        CreateArmorWidgets(Target);
    }
    for (int32 Index = ArmorWidgets.Num() - 1; Index >= 0; --Index)
    {
        UTerTargetInfoWidget* Widget = ArmorWidgets[Index];
        if (!IsValid(Widget))
        {
            ArmorWidgets.RemoveAt(Index);
            continue;
        }
        if (!Widget->GetLockOnTarget()
            || !Target->ArmorBindings.IsValidIndex(Widget->ArmorIndex))
        {
            Widget->ClearLockOnTarget();
            Widget->RemoveFromParent();
            ArmorWidgets.RemoveAt(Index);
        }
    }
    if (!ScreenBounds.bIsValid)
    {
        for (UTerTargetInfoWidget* Widget : ArmorWidgets)
        {
            Widget->SetTargetInfoEnabled(false);
        }
        return;
    }
    const bool bCanStartArmor = MarkerPhase >= ETerTargetMarkerPhase::Hold;
    if (bCanStartArmor) ArmorRevealElapsed += FMath::Max(0.0f, DeltaTime);
    TArray<UTerTargetInfoWidget*> Ordered;
    for (UTerTargetInfoWidget* Widget : ArmorWidgets)
    {
        Widget->UpdateScreenBounds(Geometry);
        if (Widget->ScreenBounds.bIsValid)
        {
            Ordered.Add(Widget);
        }
        else
        {
            Widget->SetTargetInfoEnabled(false);
        }
    }
    Ordered.Sort([](const UTerTargetInfoWidget& A, const UTerTargetInfoWidget& B)
    {
        const double HeightA = A.TargetWorldBounds.GetCenter().Z;
        const double HeightB = B.TargetWorldBounds.GetCenter().Z;
        return HeightA == HeightB ? A.ScreenBounds.GetCenter().X < B.ScreenBounds.GetCenter().X
            : HeightA > HeightB;
    });
    TArray<FBox2D> Panels;
    if (InfoPanel && InfoPanel->IsVisible())
    {
        const FVector2D Min = InfoPositionRatio * Geometry.GetLocalSize();
        // 좌우가 달라도 정보 패널의 높이 구간을 예약하여 겹침을 방지한다.
        Panels.Add(FBox2D(FVector2D(0.0, Min.Y),
            FVector2D(Geometry.GetLocalSize().X, Min.Y + InfoPanel->GetDesiredSize().Y)));
    }
    for (UTerTargetInfoWidget* Widget : Ordered)
    {
        if (!Widget->bTargetInfoEnabled
            && (!bCanStartArmor || ArmorRevealElapsed < Widget->ArmorStartDelay))
        {
            continue;
        }
        Widget->SetTargetInfoEnabled(true);
        Widget->ExtraAvoidanceBounds.Append(Panels);
        Widget->UpdateMarker(Geometry, DeltaTime);
        Widget->UpdateInfoPlacement(Geometry, DeltaTime);
        Widget->UpdateLeader(Geometry, DeltaTime);
        Widget->UpdateInfoReveal(DeltaTime);
        Widget->UpdateTextReveal(DeltaTime);
        if (Widget->InfoPanel && Widget->InfoPanel->IsVisible())
        {
            const FVector2D Min = Widget->InfoPositionRatio * Geometry.GetLocalSize();
            Panels.Add(FBox2D(FVector2D(0.0, Min.Y),
                FVector2D(Geometry.GetLocalSize().X,
                    Min.Y + Widget->InfoPanel->GetDesiredSize().Y)));
        }
    }
}

void UTerTargetInfoWidget::ClearArmorWidgets()
{
    for (UTerTargetInfoWidget* Widget : ArmorWidgets)
    {
        if (!IsValid(Widget)) continue;
        Widget->ClearLockOnTarget();
        Widget->RemoveFromParent();
    }
    ArmorWidgets.Reset();
    bArmorWidgetsCreated = false;
    ArmorRevealElapsed = 0.0f;
}

// --- 바운드 투영 / 회피 대상 수집 ---------------------------------------------------------------------------

FBox2D UTerTargetInfoWidget::ProjectWorldBounds(const FBox& Bounds,
    const FGeometry& Geometry, bool bAllowPartial) const
{
    APlayerController* Player = GetOwningPlayer();
    if (!Player || !Bounds.IsValid) return FBox2D(ForceInit);
    const FGeometry PlayerGeometry = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(Player);
    const float Scale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), UE_SMALL_NUMBER);
    FBox2D Projected(ForceInit);
    for (int32 Corner = 0; Corner < 8; ++Corner)
    {
        const FVector Point(
            (Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
            (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y,
            (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
        FVector2D Pixels;
        if (!Player->ProjectWorldLocationToScreen(Point, Pixels, true))
        {
            if (!bAllowPartial) return FBox2D(ForceInit);
            continue;
        }
        const FVector2D Absolute = PlayerGeometry.LocalToAbsolute(Pixels / Scale);
        Projected += Geometry.AbsoluteToLocal(Absolute);
    }
    return Projected;
}

void UTerTargetInfoWidget::UpdateScreenBounds(const FGeometry& Geometry)
{
    ScreenBounds.Init();
    TargetWorldBounds.Init();
    PlayerScreenBounds.Init();
    ExtraAvoidanceBounds.Reset();
    ExtraActorAvoidanceBounds.Reset();
    AvoidanceActors.RemoveAll([](const auto& Actor) { return !Actor.IsValid(); });
    AvoidanceWidgets.RemoveAll([](const auto& Widget) { return !Widget.IsValid(); });
    UTerTargetInfoComponent* Target = GetLockOnTarget();
    APlayerController* Player = GetOwningPlayer();
    if (!Target || !Player || Geometry.GetLocalSize().IsNearlyZero()) return;

    FVector WorldMin;
    FVector WorldMax;
    const bool bValidBounds = ArmorIndex == INDEX_NONE
        ? Target->GetWorldBounds(WorldMin, WorldMax)
        : Target->GetArmorWorldBounds(ArmorIndex, WorldMin, WorldMax);
    if (!bValidBounds) return;
    const FBox WorldBounds(WorldMin, WorldMax);
    TargetWorldBounds = WorldBounds;

    ScreenBounds = ProjectWorldBounds(WorldBounds, Geometry, false);

    if (UTerTargetInfoWidget* Parent = ParentHUD.Get())
    {
        // 아머 마커의 선 두께와 여백까지 전체 타겟 마커 안에 들어오도록 제한한다.
        const double MarkerMargin = (GetLineThickness() + 2.0f)
            / FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
        const FVector2D Min(
            FMath::Max(ScreenBounds.Min.X, Parent->ScreenBounds.Min.X + MarkerMargin),
            FMath::Max(ScreenBounds.Min.Y, Parent->ScreenBounds.Min.Y + MarkerMargin));
        const FVector2D Max(
            FMath::Min(ScreenBounds.Max.X, Parent->ScreenBounds.Max.X - MarkerMargin),
            FMath::Min(ScreenBounds.Max.Y, Parent->ScreenBounds.Max.Y - MarkerMargin));
        if (ScreenBounds.bIsValid && Parent->ScreenBounds.bIsValid
            && Min.X < Max.X && Min.Y < Max.Y)
        {
            ScreenBounds = FBox2D(Min, Max);
        }
        else
        {
            ScreenBounds.Init();
        }
        PlayerScreenBounds = Parent->PlayerScreenBounds;
        ExtraAvoidanceBounds = Parent->ExtraAvoidanceBounds;
        ExtraActorAvoidanceBounds = Parent->ExtraActorAvoidanceBounds;
        return;
    }

    UpdatePlayerScreenBounds(Geometry);
    UpdateExtraAvoidanceBounds(Geometry);
}

void UTerTargetInfoWidget::UpdatePlayerScreenBounds(const FGeometry& Geometry)
{
    APlayerController* Player = GetOwningPlayer();
    if (!Player) return;
    // 로컬 Pawn의 가시 메시를 회피하며 캡슐과 이펙트는 제외한다.
    if (APawn* Pawn = Player->GetPawn(); Pawn && !Pawn->IsHidden())
    {
        FBox PawnBounds(ForceInit);
        TArray<UMeshComponent*> Meshes;
        Pawn->GetComponents(Meshes);
        for (UMeshComponent* Mesh : Meshes)
        {
            if (Mesh->IsRegistered() && Mesh->IsVisible()
                && !Mesh->bOwnerNoSee && !Mesh->bHiddenInGame)
            {
                PawnBounds += Mesh->Bounds.GetBox();
            }
        }
        PlayerScreenBounds = ProjectWorldBounds(PawnBounds, Geometry, true);
    }
}

void UTerTargetInfoWidget::UpdateExtraAvoidanceBounds(const FGeometry& Geometry)
{
    APlayerController* Player = GetOwningPlayer();
    UTerTargetInfoComponent* Target = GetLockOnTarget();
    for (const TWeakObjectPtr<AActor>& Entry : AvoidanceActors)
    {
        AActor* Actor = Entry.Get();
        if (!Actor || Actor->IsHidden() || Actor->GetWorld() != GetWorld()
            || Actor == Target->GetOwner() || Actor == Player->GetPawn())
        {
            continue;
        }
        FBox ActorBounds(ForceInit);
        TArray<UMeshComponent*> Meshes;
        Actor->GetComponents(Meshes);
        for (UMeshComponent* Mesh : Meshes)
        {
            if (Mesh->IsRegistered() && Mesh->IsVisible()
                && !Mesh->bOwnerNoSee && !Mesh->bHiddenInGame)
            {
                ActorBounds += Mesh->Bounds.GetBox();
            }
        }
        const FBox2D Bounds = ProjectWorldBounds(ActorBounds, Geometry, true);
        if (Bounds.bIsValid)
        {
            ExtraActorAvoidanceBounds.Add(Bounds);
        }
    }

    const TSharedPtr<SWidget> HUDSlate = GetCachedWidget();
    const TSharedPtr<SWindow> HUDWindow = HUDSlate.IsValid()
        ? FSlateApplication::Get().FindWidgetWindow(HUDSlate.ToSharedRef()) : nullptr;
    for (const TWeakObjectPtr<UWidget>& Entry : AvoidanceWidgets)
    {
        UWidget* Widget = Entry.Get();
        if (!Widget) continue;
        const TSharedPtr<SWidget> SlateWidget = Widget->GetCachedWidget();
        if (!SlateWidget.IsValid() || !HUDWindow.IsValid()
            || FSlateApplication::Get().FindWidgetWindow(SlateWidget.ToSharedRef()) != HUDWindow)
        {
            continue;
        }
        // 부모까지 가시성을 검사하여 숨겨진 메뉴의 자식을 회피 대상에서 제외한다.
        bool bVisible = true;
        for (TSharedPtr<SWidget> Parent = SlateWidget; Parent; Parent = Parent->GetParentWidget())
        {
            if (!Parent->GetVisibility().IsVisible())
            {
                bVisible = false;
                break;
            }
        }
        const FGeometry& WidgetGeometry = Widget->GetCachedGeometry();
        const FVector2D Size = WidgetGeometry.GetLocalSize();
        if (!bVisible || Size.X <= 0.0 || Size.Y <= 0.0) continue;
        FBox2D Bounds(ForceInit);
        const FVector2D Corners[] = { FVector2D::ZeroVector, FVector2D(Size.X, 0.0),
            Size, FVector2D(0.0, Size.Y) };
        for (const FVector2D& Corner : Corners)
        {
            Bounds += Geometry.AbsoluteToLocal(WidgetGeometry.LocalToAbsolute(Corner));
        }
        ExtraAvoidanceBounds.Add(Bounds);
    }
}

// --- 패널 배치 / 지연 회피 / 경유점 -------------------------------------------------------------------------

void UTerTargetInfoWidget::UpdateInfoPlacement(const FGeometry& Geometry, float DeltaTime)
{
    bInfoFallback = false;
    if (!InfoPanel) return;
    InfoPanel->SetVisibility(ESlateVisibility::Hidden);
    const FVector2D ViewportSize = Geometry.GetLocalSize();
    if (!GetLockOnTarget() || ViewportSize.X <= 0.0 || ViewportSize.Y <= 0.0) return;
    // 이름과 체력은 같은 Designer 패널을 이동하며, 고정 배치는 회피 보간을 사용하지 않는다.
    if (IsHealthInfoFixed())
    {
        const FVector2D HUDSize = Geometry.GetLocalSize();
        const FVector2D Size = InfoPanel->GetDesiredSize();
        if (HUDSize.IsNearlyZero() || Size.IsNearlyZero()) return;
        const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
        FVector2D Position((HUDSize.X - Size.X) * 0.5,
            FMath::Max(0.0f, HealthBarTopMargin) / Scale);
        if (HealthBarPlacement == ETerTargetHealthPlacement::AboveTarget)
        {
            if (!ScreenBounds.bIsValid || ScreenBounds.Max.X <= 0.0
                || ScreenBounds.Min.X >= HUDSize.X || ScreenBounds.Max.Y <= 0.0
                || ScreenBounds.Min.Y >= HUDSize.Y) return;
            Position = FVector2D(ScreenBounds.GetCenter().X - Size.X * 0.5,
                ScreenBounds.Min.Y - Size.Y - FMath::Max(0.0f, HealthBarHeadGap) / Scale);
        }
        Position.X = FMath::Clamp(Position.X, 0.0, FMath::Max(0.0, HUDSize.X - Size.X));
        Position.Y = FMath::Clamp(Position.Y, 0.0, FMath::Max(0.0, HUDSize.Y - Size.Y));
        InfoPositionRatio = Position / HUDSize;
        bHasInfoPosition = true;
        SetInfoPanelPosition(Position);
        InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
        return;
    }
    if (!ScreenBounds.bIsValid)
    {
        UpdateFallbackInfoPlacement(Geometry, DeltaTime);
        return;
    }

    const FVector2D HUDSize = Geometry.GetLocalSize();
    const FVector2D PanelSize = InfoPanel->GetDesiredSize();
    if (PanelSize.IsNearlyZero()) return;
    // 보더 왼쪽/아래쪽 선을 마크 박스 좌상단에 맞추고, 내용만 내부 패딩만큼 안쪽에 둔다.
    if (IsInfoAttached())
    {
        if (IsLeaderReady())
        {
            AttachmentElapsed += FMath::Max(0.0f, DeltaTime);
            bInfoDetached = GetPresentation().DisplayMode == ETerTargetInfoDisplayMode::LeaderLine
                && (MarkerAnimation == ETerTargetMarkerAnimation::CornerScan
                    || AttachmentElapsed >= FMath::Max(0.0f,
                        GetPresentation().AttachedHoldDuration));
        }
        if (IsInfoAttached())
        {
            const FVector2D Corner = ScreenBounds.GetCenter()
                + (ScreenBounds.Min - ScreenBounds.GetCenter()) * MarkerExpansion;
            const float InnerPadding = FMath::Max(0.0f, GetPresentation().AttachedBorderPadding)
                / FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
            const FVector2D Position(Corner.X + InnerPadding,
                Corner.Y - PanelSize.Y - InnerPadding);
            InfoPositionRatio = Position / HUDSize;
            bHasInfoPosition = true;
            SetInfoPanelPosition(Position);
            if (MarkerPhase >= ETerTargetMarkerPhase::RoundedSquare)
            {
                InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
            }
            return;
        }
    }
    float SafeTop = HUDSize.Y * FMath::Clamp(TopExcludedRatio, 0.0f, 0.45f);
    float SafeBottom = HUDSize.Y * (1.0f - FMath::Clamp(BottomExcludedRatio, 0.0f, 0.45f));
    const UTerTargetInfoWidget* Parent = ParentHUD.Get();
    const FBox2D MonsterBounds = Parent ? Parent->ScreenBounds : ScreenBounds;
    if (ScreenBounds.Max.X <= 0.0f || ScreenBounds.Min.X >= HUDSize.X
        || ScreenBounds.Max.Y <= 0.0f || ScreenBounds.Min.Y >= HUDSize.Y
        || PanelSize.X > HUDSize.X || PanelSize.Y > HUDSize.Y)
    {
        UpdateFallbackInfoPlacement(Geometry, DeltaTime);
        return;
    }

    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const float Gap = FMath::Max(0.0f, InfoGap) / Scale;
    const float PlayerGap = FMath::Max(0.0f, PlayerBoundsGap) / Scale;
    const float PanelGap = FMath::Max(0.0f, WidgetGap) / Scale;
    if (Parent && Parent->InfoPanel && Parent->InfoPanel->IsVisible())
    {
        // 전체 타겟 정보는 아머 패널보다 위쪽에 배치한다.
        SafeTop = FMath::Max(double(SafeTop),
            (Parent->InfoPositionRatio * HUDSize).Y + Parent->InfoPanel->GetDesiredSize().Y
                + PanelGap);
    }
    if (Parent && PanelSize.Y > SafeBottom - SafeTop) return;
    const auto ScaledBounds = [](const FBox2D& Bounds, double Ratio, double Margin)
    {
        const FVector2D Extent = Bounds.GetSize() * (0.5 * Ratio) + FVector2D(Margin);
        return FBox2D(Bounds.GetCenter() - Extent, Bounds.GetCenter() + Extent);
    };
    const double InnerRatio = FMath::Clamp(ImmediateAvoidanceRatio, 0.0f, 1.0f);
    const double OuterRatio = FMath::Max(1.0f, DelayedAvoidanceRatio);
    const FBox2D TargetAvoidBounds = ScaledBounds(MonsterBounds, OuterRatio, Gap);
    TArray<FBox2D> Obstacles = { TargetAvoidBounds };
    if (PlayerScreenBounds.bIsValid)
    {
        Obstacles.Add(ScaledBounds(PlayerScreenBounds, OuterRatio, PlayerGap));
    }
    // 기존 패널과 명시적으로 등록한 회피 대상은 대기 시간 없이 피한다.
    TArray<FBox2D> ImmediateObstacles;
    ImmediateObstacles.Add(ScaledBounds(MonsterBounds, InnerRatio, 0.0));
    if (PlayerScreenBounds.bIsValid)
    {
        ImmediateObstacles.Add(ScaledBounds(PlayerScreenBounds, InnerRatio, 0.0));
    }
    for (const FBox2D& Bounds : ExtraAvoidanceBounds)
    {
        Obstacles.Add(FBox2D(Bounds.Min - FVector2D(PanelGap),
            Bounds.Max + FVector2D(PanelGap)));
    }
    for (const FBox2D& Bounds : ExtraActorAvoidanceBounds)
    {
        Obstacles.Add(FBox2D(Bounds.Min - FVector2D(Gap), Bounds.Max + FVector2D(Gap)));
    }
    for (int32 Index = PlayerScreenBounds.bIsValid ? 2 : 1; Index < Obstacles.Num(); ++Index)
    {
        ImmediateObstacles.Add(Obstacles[Index]);
    }
    const auto ClampPosition = [&](FVector2D Position)
    {
        Position.X = FMath::Clamp(Position.X, 0.0, HUDSize.X - PanelSize.X);
        Position.Y = FMath::Clamp(Position.Y, double(SafeTop), SafeBottom - PanelSize.Y);
        return Position;
    };
    const auto IsAreaClear = [&](const FVector2D& Min, const FVector2D& Max)
    {
        return IsPlacementAreaClear(FBox2D(Min, Max), Obstacles);
    };
    const auto IsPanelClear = [&](const FVector2D& Position)
    {
        return IsAreaClear(Position, Position + PanelSize);
    };

    const bool bArmorOnLeft = Parent
        && ScreenBounds.GetCenter().X < MonsterBounds.GetCenter().X;
    const bool bArmorAbove = Parent
        && ScreenBounds.GetCenter().Y <= MonsterBounds.GetCenter().Y;
    const auto PushPanelClear = [&](FVector2D& Position)
    {
        if (Parent)
        {
            // 상단 부위는 위쪽, 하단 부위는 아래쪽 배치를 먼저 시도한다.
            const double PartY = bArmorAbove ? ScreenBounds.Min.Y - Gap - PanelSize.Y
                : ScreenBounds.Max.Y + Gap;
            TArray<double, TInlineAllocator<5>> Heights = { PartY, Position.Y,
                double(SafeTop), SafeBottom - PanelSize.Y };
            for (const FBox2D& Obstacle : Obstacles)
            {
                Heights.Add(Obstacle.Min.Y - PanelSize.Y);
                Heights.Add(Obstacle.Max.Y);
            }
            for (int32 SideIndex = 0; SideIndex < 2; ++SideIndex)
            {
                const bool bLeft = SideIndex == 0 ? bArmorOnLeft : !bArmorOnLeft;
                const bool bAlreadyOnSide = bLeft
                    ? Position.X + PanelSize.X <= TargetAvoidBounds.Min.X
                    : Position.X >= TargetAvoidBounds.Max.X;
                const double X = bAlreadyOnSide ? Position.X : bLeft
                    ? TargetAvoidBounds.Min.X - PanelSize.X : TargetAvoidBounds.Max.X;
                double BestDistance = TNumericLimits<double>::Max();
                FVector2D Result = Position;
                bool bFound = false;
                for (int32 HeightPass = 0; HeightPass < 2 && !bFound; ++HeightPass)
                {
                    for (double Y : Heights)
                    {
                        const FVector2D Candidate = ClampPosition(FVector2D(X, Y));
                        const bool bOnSide = bLeft
                            ? Candidate.X + PanelSize.X <= TargetAvoidBounds.Min.X
                            : Candidate.X >= TargetAvoidBounds.Max.X;
                        const bool bPreferredHeight = bArmorAbove
                            ? Candidate.Y + PanelSize.Y <= ScreenBounds.Min.Y - Gap
                            : Candidate.Y >= ScreenBounds.Max.Y + Gap;
                        const double Distance = FMath::Abs(Candidate.Y - PartY);
                        if (bOnSide && (HeightPass != 0 || bPreferredHeight)
                            && IsPanelClear(Candidate) && Distance < BestDistance)
                        {
                            Result = Candidate;
                            BestDistance = Distance;
                            bFound = true;
                        }
                    }
                }
                if (bFound)
                {
                    Position = Result;
                    return true;
                }
            }
            return false;
        }
        // 상단 모서리와 일반 표시 영역을 먼저 찾고, 불가능할 때 고정 HUD로 전환한다.
        const double TopY = TargetAvoidBounds.Min.Y - PanelSize.Y;
        const double RightX = bHasInfoPosition && Position.X >= TargetAvoidBounds.Max.X
            ? Position.X : TargetAvoidBounds.Max.X;
        const double LeftX = bHasInfoPosition
            && Position.X + PanelSize.X <= TargetAvoidBounds.Min.X
            ? Position.X : TargetAvoidBounds.Min.X - PanelSize.X;
        const FVector2D Candidates[] = {
            FVector2D(RightX, TopY),
            FVector2D(LeftX, TopY) };
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Candidates); ++Index)
        {
            const FVector2D Candidate = Candidates[Index];
            if (Candidate.X >= 0.0 && Candidate.X + PanelSize.X <= HUDSize.X
                && Candidate.Y >= SafeTop && Candidate.Y + PanelSize.Y <= SafeBottom
                && IsPanelClear(Candidate))
            {
                Position = Candidate;
                return true;
            }
        }
        if (PanelSize.Y > SafeBottom - SafeTop) return false;
        TArray<double, TInlineAllocator<8>> Xs = { Position.X, RightX, LeftX,
            0.0, HUDSize.X - PanelSize.X };
        TArray<double, TInlineAllocator<8>> Ys = { TopY, Position.Y,
            double(SafeTop), SafeBottom - PanelSize.Y };
        for (const FBox2D& Obstacle : Obstacles)
        {
            Xs.Add(Obstacle.Min.X - PanelSize.X);
            Xs.Add(Obstacle.Max.X);
            Ys.Add(Obstacle.Min.Y - PanelSize.Y);
            Ys.Add(Obstacle.Max.Y);
        }
        const FVector2D Preferred(Position.X, TopY);
        double BestDistance = TNumericLimits<double>::Max();
        FVector2D Result = Position;
        bool bFound = false;
        for (double X : Xs)
        {
            for (double Y : Ys)
            {
                const FVector2D Candidate = ClampPosition(FVector2D(X, Y));
                const double Distance = FVector2D::DistSquared(Candidate, Preferred);
                if (IsPanelClear(Candidate) && Distance < BestDistance)
                {
                    Result = Candidate;
                    BestDistance = Distance;
                    bFound = true;
                }
            }
        }
        Position = Result;
        return bFound;
    };

    double PreferredHeight = TargetAvoidBounds.Min.Y - PanelSize.Y;
    if (Parent)
    {
        PreferredHeight = bArmorAbove ? ScreenBounds.Min.Y - Gap - PanelSize.Y
            : ScreenBounds.Max.Y + Gap;
    }
    const double PreferredY = FMath::Clamp(PreferredHeight,
        double(SafeTop), SafeBottom - PanelSize.Y);
    const double InitialX = bArmorOnLeft
        ? TargetAvoidBounds.Min.X - PanelSize.X : TargetAvoidBounds.Max.X;
    FVector2D Position = bHasInfoPosition ? InfoPositionRatio * HUDSize
        : ClampPosition(FVector2D(InitialX, PreferredY));
    const FVector2D PreviousPosition = Position;
    const FBox2D PlayerAvoidBounds = PlayerScreenBounds.bIsValid
        ? ScaledBounds(PlayerScreenBounds, OuterRatio, PlayerGap) : FBox2D(ForceInit);
    const bool bWaitForAvoidance = ShouldWaitForAvoidance(
        FBox2D(PreviousPosition, PreviousPosition + PanelSize), TargetAvoidBounds,
        PlayerAvoidBounds, ImmediateObstacles,
        PreviousPosition != ClampPosition(PreviousPosition), DeltaTime);
    if (bHasInfoPosition && !bWaitForAvoidance)
    {
        // 수평 위치는 유지하되 몬스터와의 최대 거리를 초과한 만큼만 보정한다.
        const double TowardTarget = MonsterBounds.Min.X > Position.X + PanelSize.X
            ? MonsterBounds.Min.X - Position.X - PanelSize.X
            : FMath::Min(MonsterBounds.Max.X - Position.X, 0.0);
        const double Distance = FMath::Abs(TowardTarget);
        const double Limit = FMath::Max(InfoFollowDistance, InfoGap) / Scale;
        if (Distance > Limit)
        {
            const double Excess = FMath::Sign(TowardTarget) * (Distance - Limit);
            const FVector2D Goal = ClampPosition(Position + FVector2D(Excess, 0.0));
            Position = Goal;
        }
    }
    FVector2D Goal = Position;
    if (!bWaitForAvoidance && !PushPanelClear(Goal))
    {
        UpdateFallbackInfoPlacement(Geometry, DeltaTime);
        return;
    }
    if (bHasInfoPosition)
    {
        Goal = FindInfoMovementWaypoint(PreviousPosition, Goal, PanelSize, HUDSize, Obstacles);
        const double Alpha = 1.0 - FMath::Exp(-FMath::Max(0.1f, InfoFollowSpeed)
            * FMath::Max(0.0f, DeltaTime));
        Position = FMath::Lerp(PreviousPosition, Goal, Alpha);
    }
    else
    {
        // 최초 위치는 즉시 설정하고 이후 이동은 보간한다.
        Position = Goal;
    }
    bHasInfoPosition = true;
    InfoPositionRatio = Position / HUDSize;

    SetInfoPanelPosition(Position);
    if (!Parent || MarkerPhase >= ETerTargetMarkerPhase::Hold)
    {
        InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
}

bool UTerTargetInfoWidget::ShouldWaitForAvoidance(const FBox2D& PanelBounds,
    const FBox2D& MonsterAvoidBounds, const FBox2D& PlayerAvoidBounds,
    const TArray<FBox2D>& ImmediateObstacles, bool bOutsideSafeArea, float DeltaTime)
{
    const auto OverlapsPanel = [&](const FBox2D& Bounds)
    {
        return Bounds.bIsValid && PanelBounds.Max.X > Bounds.Min.X
            && PanelBounds.Min.X < Bounds.Max.X
            && PanelBounds.Max.Y > Bounds.Min.Y
            && PanelBounds.Min.Y < Bounds.Max.Y;
    };
    const bool bMonsterOverlap = OverlapsPanel(MonsterAvoidBounds);
    const bool bPlayerOverlap = OverlapsPanel(PlayerAvoidBounds);
    // 몬스터와 플레이어 접촉 시간을 따로 계산하여 번갈아 접촉한 시간을 합산하지 않는다.
    MonsterAvoidanceElapsed = bHasInfoPosition && bMonsterOverlap
        ? MonsterAvoidanceElapsed + FMath::Max(0.0f, DeltaTime) : 0.0f;
    PlayerAvoidanceElapsed = bHasInfoPosition && bPlayerOverlap
        ? PlayerAvoidanceElapsed + FMath::Max(0.0f, DeltaTime) : 0.0f;
    const bool bImmediateOverlap = ImmediateObstacles.ContainsByPredicate(OverlapsPanel);
    const bool bDelayExpired = (bMonsterOverlap && MonsterAvoidanceElapsed >= AvoidanceDelay)
        || (bPlayerOverlap && PlayerAvoidanceElapsed >= AvoidanceDelay);
    if (!bMonsterOverlap && !bPlayerOverlap)
    {
        bAvoidanceMoving = false;
    }
    else if (bImmediateOverlap || bDelayExpired)
    {
        // 회피가 시작되면 외곽 영역을 벗어날 때까지 추가 대기 없이 이동한다.
        bAvoidanceMoving = true;
    }
    return bHasInfoPosition && (bMonsterOverlap || bPlayerOverlap)
        && !bImmediateOverlap && !bOutsideSafeArea && !bAvoidanceMoving;
}

bool UTerTargetInfoWidget::IsPlacementAreaClear(const FBox2D& Area,
    const TArray<FBox2D>& Obstacles)
{
    for (const FBox2D& Obstacle : Obstacles)
    {
        if (Area.Max.X > Obstacle.Min.X && Area.Min.X < Obstacle.Max.X
            && Area.Max.Y > Obstacle.Min.Y && Area.Min.Y < Obstacle.Max.Y)
        {
            return false;
        }
    }
    return true;
}

FVector2D UTerTargetInfoWidget::FindInfoMovementWaypoint(const FVector2D& PreviousPosition,
    const FVector2D& Goal, const FVector2D& PanelSize, const FVector2D& HUDSize,
    const TArray<FBox2D>& Obstacles) const
{
    const auto IsSweepClear = [&](const FVector2D& Start, const FVector2D& Finish)
    {
        const FVector2D SweepMin(FMath::Min(Start.X, Finish.X), FMath::Min(Start.Y, Finish.Y));
        const FVector2D SweepMax(FMath::Max(Start.X, Finish.X) + PanelSize.X,
            FMath::Max(Start.Y, Finish.Y) + PanelSize.Y);
        return IsPlacementAreaClear(FBox2D(SweepMin, SweepMax), Obstacles);
    };
    if (IsPlacementAreaClear(FBox2D(PreviousPosition, PreviousPosition + PanelSize), Obstacles)
        && !IsSweepClear(PreviousPosition, Goal))
    {
        // 직선 이동이 막히면 장애물을 통과하지 않는 모서리 경유점을 찾는다.
        TArray<FVector2D, TInlineAllocator<10>> Corners = {
            FVector2D(PreviousPosition.X, Goal.Y), FVector2D(Goal.X, PreviousPosition.Y) };
        for (const FBox2D& Obstacle : Obstacles)
        {
            const double Xs[] = { Obstacle.Min.X - PanelSize.X, Obstacle.Max.X };
            const double Ys[] = { Obstacle.Min.Y - PanelSize.Y, Obstacle.Max.Y };
            for (double X : Xs)
            {
                for (double Y : Ys)
                {
                    Corners.Add(FVector2D(X, Y));
                }
            }
        }
        FVector2D Waypoint = PreviousPosition;
        double BestDistance = TNumericLimits<double>::Max();
        for (const FVector2D& Corner : Corners)
        {
            const double Distance = FVector2D::Distance(PreviousPosition, Corner)
                + FVector2D::Distance(Corner, Goal);
            // 최종 위치는 안전 영역에 제한하고 경유점은 전체 뷰포트에서 찾는다.
            if (Corner.X >= 0.0 && Corner.Y >= 0.0
                && Corner.X + PanelSize.X <= HUDSize.X
                && Corner.Y + PanelSize.Y <= HUDSize.Y
                && IsSweepClear(PreviousPosition, Corner) && IsSweepClear(Corner, Goal)
                && Distance < BestDistance)
            {
                Waypoint = Corner;
                BestDistance = Distance;
            }
        }
        return Waypoint;
    }
    return Goal;
}

void UTerTargetInfoWidget::UpdateFallbackInfoPlacement(const FGeometry& Geometry, float DeltaTime)
{
    if (ParentHUD.IsValid() || !GetLockOnTarget() || !InfoPanel || !bTargetInfoEnabled) return;
    const FVector2D Size = Geometry.GetLocalSize();
    if (Size.IsNearlyZero()) return;
    const FVector2D PanelSize = InfoPanel->GetDesiredSize();
    const double Gap = FMath::Max(0.0f, InfoGap) / FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const FVector2D Goal(FMath::Max(0.0, (Size.X - PanelSize.X) * 0.5),
        FMath::Min(Gap, FMath::Max(0.0, Size.Y - PanelSize.Y)));
    const double Alpha = 1.0 - FMath::Exp(-FMath::Max(0.1f, InfoFollowSpeed)
        * FMath::Max(0.0f, DeltaTime));
    const FVector2D Position = bHasInfoPosition
        ? FMath::Lerp(InfoPositionRatio * Size, Goal, Alpha) : Goal;
    bInfoFallback = true;
    bHasInfoPosition = true;
    InfoPositionRatio = Position / Size;
    SetInfoPanelPosition(Position);
    // 일반 배치가 불가능할 때만 중앙 상단 고정 HUD를 사용한다.
    InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UTerTargetInfoWidget::SetInfoPanelPosition(FVector2D Position)
{
    if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(InfoPanel->Slot))
    {
        CanvasSlot->SetAnchors(FAnchors(0.0f));
        CanvasSlot->SetAlignment(FVector2D::ZeroVector);
        CanvasSlot->SetAutoSize(true);
        CanvasSlot->SetPosition(Position);
    }
    else if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(InfoPanel->Slot))
    {
        // Overlay의 원점과 DesiredSize를 기준으로 Canvas와 같은 위치를 적용한다.
        OverlaySlot->SetHorizontalAlignment(HAlign_Left);
        OverlaySlot->SetVerticalAlignment(VAlign_Top);
        OverlaySlot->SetPadding(FMargin(0.0f));
        InfoPanel->SetRenderTranslation(Position);
    }
}

// --- 머티리얼 / 표시 애니메이션 -----------------------------------------------------------------------------

void UTerTargetInfoWidget::RefreshMaterials()
{
    MarkerMID = nullptr;
    LeaderMID = nullptr;
    MarkerBrush.SetResourceObject(nullptr);
    LeaderBrush.SetResourceObject(nullptr);
    if (MarkerMaterial)
    {
        MarkerMID = UMaterialInstanceDynamic::Create(MarkerMaterial, this);
        MarkerBrush.SetResourceObject(MarkerMID);
        MarkerBrush.DrawAs = ESlateBrushDrawType::Image;
    }
    if (LeaderMaterial)
    {
        LeaderMID = UMaterialInstanceDynamic::Create(LeaderMaterial, this);
        LeaderBrush.SetResourceObject(LeaderMID);
        LeaderBrush.DrawAs = ESlateBrushDrawType::Image;
    }
}

void UTerTargetInfoWidget::UpdateToggleAnimation(float DeltaTime)
{
    if (!bToggleAnimating) return;
    ToggleElapsed += FMath::Max(0.0f, DeltaTime);
    if (ToggleElapsed < ToggleDelay) return;
    if (bTargetInfoEnabled)
    {
        // 아머별 표시 지연 후 불투명도를 복원하고 리드라인의 기존 점멸 연출을 사용한다.
        SetRenderOpacity(1.0f);
        bToggleAnimating = false;
        return;
    }
    const float Progress = LeaderBlinkDuration > 0.0f
        ? FMath::Clamp((ToggleElapsed - ToggleDelay) / LeaderBlinkDuration, 0.0f, 1.0f) : 1.0f;
    const float Pulse = GetBlinkPulse(Progress);
    SetRenderOpacity(ToggleStartOpacity * (1.0f - Progress) * Pulse);
    if (Progress >= 1.0f)
    {
        // 지연된 아머 숨김이 끝날 때까지 부모 HUD의 Tick을 유지한다.
        if (!ParentHUD.IsValid() && ArmorWidgets.ContainsByPredicate(
            [](const UTerTargetInfoWidget* Widget)
            {
                return IsValid(Widget) && Widget->bToggleAnimating;
            }))
        {
            return;
        }
        SetVisibility(ESlateVisibility::Hidden);
        bToggleAnimating = false;
    }
}

void UTerTargetInfoWidget::ResetMarkerAnimation()
{
    bTargetChangeAnimation = false;
    if (MarkerAnimation == ETerTargetMarkerAnimation::CornerScan) bHasPlayedIntro = false;
    ScanElapsed = 0.0f;
    bWasInfoBorderAttached = false;
    InfoBorderFadeElapsed = -1.0f;
    ResetTextReveal();
    AttachmentElapsed = 0.0f;
    bInfoDetached = bHasPlayedIntro;
    MarkerPhase = !GetLockOnTarget() ? ETerTargetMarkerPhase::None
        : !bHasPlayedIntro ? ETerTargetMarkerPhase::Dot
        : GetPresentation().MarkerEnd == ETerTargetMarkerEndMode::KeepBox
            ? ETerTargetMarkerPhase::Hold : ETerTargetMarkerPhase::Settled;
    CornerElapsed = bHasPlayedIntro ? FMath::Max(0.0f, GetPresentation().CornerDuration)
        + FMath::Max(0.0f, GetPresentation().CornerDotFinishDuration) : -1.0f;
    MarkerElapsed = 0.0f;
    MarkerExpansion = 0.0f;
    ResetLeaderAnimation();
    InfoRevealPhase = bHasPlayedIntro ? EInfoRevealPhase::Complete : EInfoRevealPhase::Waiting;
    InfoRevealElapsed = 0.0f;
    InfoLineProgress = 0.0f;
}

void UTerTargetInfoWidget::PlayLockOnAnimation()
{
    ResetMarkerAnimation();
}

void UTerTargetInfoWidget::PlayTargetChangeAnimation()
{
    if (!GetLockOnTarget()) return;
    // 박스 생성·축소는 생략하고, 연결점과 정보 텍스트만 새 대상에 맞춰 재생한다.
    ResetMarkerAnimation();
    bTargetChangeAnimation = true;
    bHasPlayedIntro = true;
    bHasInfoPosition = false;
    bInfoDetached = true;
    ScanElapsed = GetScanEraseStartTime() + GetScanEraseDuration();
    const bool bKeepBox = MarkerAnimation == ETerTargetMarkerAnimation::Scale
        && GetPresentation().MarkerEnd == ETerTargetMarkerEndMode::KeepBox;
    MarkerPhase = bKeepBox ? ETerTargetMarkerPhase::Hold : ETerTargetMarkerPhase::Settled;
    MarkerExpansion = bKeepBox ? 1.0f : 0.0f;
    CornerElapsed = FMath::Max(0.0f, GetPresentation().CornerDuration)
        + FMath::Max(0.0f, GetPresentation().CornerDotFinishDuration);
    InfoRevealPhase = EInfoRevealPhase::Complete;
}

void UTerTargetInfoWidget::ResetLeaderAnimation()
{
    bLeaderVisible = false;
    LeaderElapsed = 0.0f;
    LeaderStartAlpha = 0.0f;
    LeaderAlpha = 0.0f;
    LeaderBounds.Init();
    bLeaderConnectionInitialized = false;
    bLeaderAngleInitialized = false;
}

void UTerTargetInfoWidget::UpdateMarker(const FGeometry& Geometry, float DeltaTime)
{
    if (!GetLockOnTarget())
    {
        MarkerPhase = ETerTargetMarkerPhase::None;
        return;
    }
    if (ScreenBounds.bIsValid)
    {
        bHasPlayedIntro = true;
    }
    if (MarkerAnimation == ETerTargetMarkerAnimation::CornerScan)
    {
        UpdateCornerScan(DeltaTime);
        return;
    }
    // 각 WBP가 시계와 MID를 소유한다. Scale 재표시는 종료 상태에서 시작한다.
    const FTerTargetInfoPresentation& Settings = GetPresentation();
    const float CornerDuration = Settings.bAnimateCorners
        ? FMath::Max(0.0f, Settings.CornerDuration)
            + FMath::Max(0.0f, Settings.CornerDotFinishDuration) : 0.0f;
    const ETerTargetMarkerPhase PreviousPhase = MarkerPhase;
    MarkerElapsed += FMath::Max(0.0f, DeltaTime);
    while (MarkerPhase != ETerTargetMarkerPhase::Settled
        && MarkerPhase != ETerTargetMarkerPhase::None)
    {
        if (MarkerPhase == ETerTargetMarkerPhase::Hold
            && Settings.MarkerEnd == ETerTargetMarkerEndMode::KeepBox) break;
        const float Duration = MarkerPhase == ETerTargetMarkerPhase::Hold
            ? FMath::Max(CornerDuration, MarkerHoldDuration)
            : MarkerPhase == ETerTargetMarkerPhase::Shrink
                ? FMath::Max(0.0f, MarkerShrinkDuration) : FMath::Max(0.0f, MarkerStageDuration);
        if (MarkerElapsed < Duration)
        {
            break;
        }
        MarkerElapsed -= Duration;
        MarkerPhase = static_cast<ETerTargetMarkerPhase>(static_cast<uint8>(MarkerPhase) + 1);
    }
    // Square 변형이 끝나 Hold에 진입하는 순간부터 독립 시계를 시작한다.
    if (MarkerPhase == ETerTargetMarkerPhase::Hold)
    {
        if (PreviousPhase < ETerTargetMarkerPhase::Hold) CornerElapsed = MarkerElapsed;
        else if (CornerElapsed >= 0.0f) CornerElapsed += FMath::Max(0.0f, DeltaTime);
    }
    const float Duration = MarkerPhase == ETerTargetMarkerPhase::Shrink
        ? MarkerShrinkDuration : MarkerStageDuration;
    float Progress = Duration > 0.0f ? FMath::Clamp(MarkerElapsed / Duration, 0.0f, 1.0f)
        : 1.0f;
    const UCurveFloat* Curve = MarkerPhase == ETerTargetMarkerPhase::Shrink
        ? MarkerShrinkCurve.Get() : MarkerTransitionCurve.Get();
    if (Curve)
    {
        Progress = FMath::Clamp(Curve->GetFloatValue(Progress), 0.0f, 1.0f);
    }
    MarkerExpansion = MarkerPhase == ETerTargetMarkerPhase::Dot ? 0.0f
        : MarkerPhase == ETerTargetMarkerPhase::Circle ? Progress
        : MarkerPhase == ETerTargetMarkerPhase::Shrink
            ? 1.0f - FMath::Clamp(Progress * 3.0f - 2.0f, 0.0f, 1.0f)
        : MarkerPhase == ETerTargetMarkerPhase::Settled ? 0.0f : 1.0f;
    float Shape = MarkerPhase == ETerTargetMarkerPhase::RoundedSquare ? Progress
        : MarkerPhase >= ETerTargetMarkerPhase::Square ? 1.0f : 0.0f;
    float Corner = MarkerPhase == ETerTargetMarkerPhase::Square ? 1.0f - Progress
        : MarkerPhase >= ETerTargetMarkerPhase::Hold ? 0.0f : 1.0f;
    if (MarkerPhase == ETerTargetMarkerPhase::Shrink)
    {
        // 사각형 → 둥근 사각형 → 원 순서로 변형한 뒤 점으로 축소한다.
        Corner = FMath::Clamp(Progress * 3.0f, 0.0f, 1.0f);
        Shape = 1.0f - FMath::Clamp(Progress * 3.0f - 1.0f, 0.0f, 1.0f);
    }
    if (MarkerMID && ScreenBounds.bIsValid)
    {
        const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
        const FVector2D Pixels = ScreenBounds.GetSize() * Scale;
        MarkerMID->SetVectorParameterValue(TEXT("Size"), FLinearColor(Pixels.X, Pixels.Y, 0, 0));
        MarkerMID->SetScalarParameterValue(TEXT("Thickness"), GetLineThickness());
        MarkerMID->SetScalarParameterValue(TEXT("Expansion"), MarkerExpansion);
        MarkerMID->SetScalarParameterValue(TEXT("Shape"), Shape);
        MarkerMID->SetScalarParameterValue(TEXT("Corner"), Corner);
    }
}

// --- Corner Scan 시간 / 그리기 ------------------------------------------------------------------------

float UTerTargetInfoWidget::GetScanInnerExpandDuration() const
{
    return FMath::Clamp(CornerScan.InnerExpandDuration, 0.0f,
        FMath::Max(0.01f, CornerScan.GrowDuration) * 0.95f);
}

float UTerTargetInfoWidget::GetScanInnerArrivalTime() const
{
    return FMath::Max(0.0f, CornerScan.DotDuration) + GetScanInnerExpandDuration();
}

float UTerTargetInfoWidget::GetScanInnerEndTime() const
{
    return GetScanInnerArrivalTime()
        + FMath::Max(0.0f, CornerScan.InnerBlinkDuration)
        + FMath::Max(0.0f, CornerScan.InnerFadeDuration);
}

float UTerTargetInfoWidget::GetScanEraseStartTime() const
{
    return FMath::Max(GetScanInnerEndTime(), FMath::Max(0.0f, CornerScan.DotDuration)
        + FMath::Max(0.01f, CornerScan.GrowDuration)) + FMath::Max(0.0f, CornerScan.HoldDuration);
}

bool UTerTargetInfoWidget::IsScanInfoReady() const
{
    return MarkerAnimation != ETerTargetMarkerAnimation::CornerScan
        || ScanElapsed >= GetScanInnerEndTime();
}

bool UTerTargetInfoWidget::IsLeaderReady() const
{
    if (MarkerAnimation != ETerTargetMarkerAnimation::CornerScan)
        return MarkerPhase >= ETerTargetMarkerPhase::Hold;
    // 내부 점 도착 즉시 리드라인을 시작하고, 점멸/페이드와 스캔 정보는 별도로 진행한다.
    return ScanElapsed >= GetScanInnerArrivalTime();
}

float UTerTargetInfoWidget::GetScanEraseDuration() const
{
    return FMath::Max(0.01f, CornerScan.EraseDuration) + FMath::Max(0.0f, CornerScan.EraseStagger);
}

float UTerTargetInfoWidget::EvaluateScanProgress(const UCurveFloat* Curve, float Time,
    bool bEaseOut)
{
    Time = FMath::Clamp(Time, 0.0f, 1.0f);
    if (Time <= 0.0f || Time >= 1.0f) return Time;
    if (Curve) return FMath::Clamp(Curve->GetFloatValue(Time), 0.0f, 1.0f);
    return bEaseOut ? FMath::InterpEaseOut(0.0f, 1.0f, Time, 3.0f) : Time;
}

void UTerTargetInfoWidget::UpdateCornerScan(float DeltaTime)
{
    if (!ScreenBounds.bIsValid) return;
    ScanElapsed += FMath::Max(0.0f, DeltaTime);
    const float DotEnd = FMath::Max(0.0f, CornerScan.DotDuration);
    const float GrowEnd = DotEnd + FMath::Max(0.01f, CornerScan.GrowDuration);
    const float EraseStart = GetScanEraseStartTime();
    const float EraseEnd = EraseStart + GetScanEraseDuration();
    // Hold는 외부 모서리 완성 이벤트이며, 내부 점 소멸 이벤트와 별도로 아머를 시작한다.
    MarkerPhase = ScanElapsed < DotEnd ? ETerTargetMarkerPhase::Dot
        : ScanElapsed < GrowEnd ? ETerTargetMarkerPhase::RoundedSquare
        : ScanElapsed < EraseStart ? ETerTargetMarkerPhase::Hold
        : ScanElapsed < EraseEnd ? ETerTargetMarkerPhase::Shrink
        : ETerTargetMarkerPhase::Settled;
    MarkerElapsed = FMath::Max(0.0f, ScanElapsed - EraseStart);
    // 선 조각은 원래 바운드에서 소멸하고, 리드라인 연결점만 렌더 바운드 중앙으로 수렴한다.
    const float EraseDuration = EraseEnd - EraseStart;
    MarkerExpansion = 1.0f - EvaluateScanProgress(CornerScan.LeaderConvergeCurve,
        MarkerElapsed / FMath::Max(UE_SMALL_NUMBER, EraseDuration));
}

FVector2D UTerTargetInfoWidget::GetMarkerPerimeterPoint(double Distance) const
{
    const FVector2D Size = ScreenBounds.GetSize();
    const double Perimeter = 2.0 * (Size.X + Size.Y);
    if (Perimeter <= UE_SMALL_NUMBER) return ScreenBounds.Min;
    Distance = FMath::Fmod(Distance, Perimeter);
    if (Distance < 0.0) Distance += Perimeter;
    if (Distance <= Size.X) return ScreenBounds.Min + FVector2D(Distance, 0.0);
    Distance -= Size.X;
    if (Distance <= Size.Y) return FVector2D(ScreenBounds.Max.X, ScreenBounds.Min.Y + Distance);
    Distance -= Size.Y;
    if (Distance <= Size.X) return ScreenBounds.Max - FVector2D(Distance, 0.0);
    return FVector2D(ScreenBounds.Min.X, ScreenBounds.Max.Y - (Distance - Size.X));
}

void UTerTargetInfoWidget::PaintCornerScan(const FGeometry& Geometry,
    FSlateWindowElementList& OutDrawElements, int32 LayerId, const FLinearColor& Tint) const
{
    if (MarkerPhase == ETerTargetMarkerPhase::Settled) return;
    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const FVector2D Size = ScreenBounds.GetSize();
    if (Size.X <= 0.0 || Size.Y <= 0.0) return;
    const double Length = FMath::Min(FMath::Max(0.0f, CornerScan.CornerLength) / Scale,
        FMath::Min(Size.X, Size.Y) * 0.5);
    const double DotSize = FMath::Max(0.0f, CornerScan.DotSize) / Scale;
    FLinearColor Color = MarkerColor;
    if (MarkerMID) MarkerMID->GetVectorParameterValue(FMaterialParameterInfo(TEXT("MarkerColor")),
        Color);
    Color *= Tint;
    const float GrowthTime = ScanElapsed - FMath::Max(0.0f, CornerScan.DotDuration);
    const float GrowDuration = FMath::Max(0.01f, CornerScan.GrowDuration);
    const float Growth = EvaluateScanProgress(CornerScan.GrowthCurve,
        GrowthTime / GrowDuration, true);
    const float DotTime = FMath::Clamp(ScanElapsed
        / FMath::Max(UE_SMALL_NUMBER, CornerScan.DotDuration), 0.0f, 1.0f);
    const float DotOpacity = CornerScan.DotOpacityCurve
        ? FMath::Clamp(CornerScan.DotOpacityCurve->GetFloatValue(DotTime), 0.0f, 1.0f) : 1.0f;
    const float EraseStart = GetScanEraseStartTime();
    const double Perimeter = 2.0 * (Size.X + Size.Y);
    const double Corners[] = { 0.0, Size.X, Size.X + Size.Y, 2.0 * Size.X + Size.Y };
    const float Staggers[] = { 0.0f, 0.65f, 0.25f, 1.0f };
    const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
    for (int32 Index = 0; Index < 4; ++Index)
    {
        if (GrowthTime < 0.0f)
        {
            FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
                Geometry.ToPaintGeometry(FVector2D(DotSize), FSlateLayoutTransform(
                    GetMarkerPerimeterPoint(Corners[Index]) - FVector2D(DotSize * 0.5))),
                Brush, ESlateDrawEffect::None, Color * FLinearColor(1, 1, 1, DotOpacity));
            continue;
        }
        // 모서리별 시간차를 두고 둘레를 시계방향으로 따라가며 선 길이를 줄인다.
        const float Erase = EvaluateScanProgress(CornerScan.EraseCurve,
            (ScanElapsed - EraseStart
            - FMath::Max(0.0f, CornerScan.EraseStagger) * Staggers[Index])
            / FMath::Max(0.01f, CornerScan.EraseDuration));
        if (Erase >= 1.0f) continue;
        const double Start = Corners[Index] - Length * Growth + Erase * Length * 3.0;
        const double End = Start + 2.0 * Length * Growth * (1.0 - Erase);
        TArray<FVector2D> Points;
        Points.Add(GetMarkerPerimeterPoint(Start));
        for (int32 Cycle = -1; Cycle <= 1; ++Cycle)
        {
            for (double Corner : Corners)
            {
                const double Boundary = Corner + Cycle * Perimeter;
                if (Boundary > Start && Boundary < End)
                    Points.Add(GetMarkerPerimeterPoint(Boundary));
            }
        }
        Points.Add(GetMarkerPerimeterPoint(End));
        FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geometry.ToPaintGeometry(),
            Points, ESlateDrawEffect::None, Color, true, GetLineThickness() / Scale);
    }
    const float ExpandDuration = GetScanInnerExpandDuration();
    float Expand = ExpandDuration > 0.0f
        ? EvaluateScanProgress(CornerScan.InnerExpansionCurve,
            GrowthTime / ExpandDuration, true) : 1.0f;
    if (GrowthTime < 0.0f) Expand = 0.0f;
    const float BlinkTime = GrowthTime - ExpandDuration;
    const float BlinkDuration = FMath::Max(0.0f, CornerScan.InnerBlinkDuration);
    const float FadeDuration = FMath::Max(0.0f, CornerScan.InnerFadeDuration);
    float Alpha = 1.0f;
    if (BlinkTime >= BlinkDuration)
        Alpha = FadeDuration > 0.0f
            ? 1.0f - EvaluateScanProgress(CornerScan.InnerFadeCurve,
                (BlinkTime - BlinkDuration) / FadeDuration) : 0.0f;
    else if (BlinkTime >= 0.0f)
    {
        Alpha = CornerScan.InnerBlinkCurve
            ? FMath::Clamp(CornerScan.InnerBlinkCurve->GetFloatValue(
                BlinkTime / FMath::Max(UE_SMALL_NUMBER, BlinkDuration)), 0.0f, 1.0f)
            : FMath::Fmod(BlinkTime, FMath::Max(0.01f, CornerScan.BlinkInterval))
                < FMath::Max(0.01f, CornerScan.BlinkInterval) * 0.5f ? 1.0f : 0.0f;
    }
    if (GrowthTime < 0.0f) Alpha *= DotOpacity;
    if (Alpha <= 0.0f) return;
    Color.A *= Alpha;
    // 반경의 상한을 두지 않아 내부 점이 외부 사각형 밖까지 확장될 수 있다.
    const FVector2D Extent = Size * 0.5
        * FMath::Lerp(FMath::Max(0.0f, CornerScan.InnerStartRatio),
            FMath::Max(0.0f, CornerScan.InnerEndRatio), Expand);
    const FVector2D Center = ScreenBounds.GetCenter();
    const FVector2D Dots[] = { FVector2D(0.0, -Extent.Y), FVector2D(Extent.X, 0.0),
        FVector2D(0.0, Extent.Y), FVector2D(-Extent.X, 0.0) };
    for (const FVector2D& Offset : Dots)
    {
        FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
            Geometry.ToPaintGeometry(FVector2D(DotSize),
                FSlateLayoutTransform(Center + Offset - FVector2D(DotSize * 0.5))),
            Brush, ESlateDrawEffect::None, Color);
    }
}

float UTerTargetInfoWidget::GetCornerProgress() const
{
    if (CornerElapsed < 0.0f) return 0.0f;
    const FTerTargetInfoPresentation& Settings = GetPresentation();
    const float Duration = FMath::Max(0.0f, Settings.CornerDuration);
    const float Time = Duration > 0.0f ? FMath::Clamp(CornerElapsed / Duration, 0.0f, 1.0f) : 1.0f;
    // 커브 끝값과 무관하게 시작과 결합 위치를 보장한다.
    if (Time <= 0.0f || Time >= 1.0f) return Time;
    if (Settings.CornerMovementCurve)
        return FMath::Clamp(Settings.CornerMovementCurve->GetFloatValue(Time), 0.0f, 1.0f);
    return FMath::InterpEaseOut(0.0f, 1.0f, Time, 3.0f);
}

bool UTerTargetInfoWidget::IsCornerDotVisible() const
{
    const FTerTargetInfoPresentation& Settings = GetPresentation();
    if (!Settings.bAnimateCorners || MarkerPhase != ETerTargetMarkerPhase::Hold
        || CornerElapsed < 0.0f || Settings.CornerDuration <= 0.0f) return false;
    const float EndTime = Settings.CornerDuration
        + FMath::Max(0.0f, Settings.CornerDotFinishDuration);
    if (CornerElapsed >= EndTime) return false;
    const float Period = FMath::Max(0.01f, Settings.CornerDotBlinkInterval);
    // 마지막 반 주기부터 결합 직후까지 켜서, 꺼진 상태로 연출이 끝나지 않게 한다.
    if (CornerElapsed >= Settings.CornerDuration - Period * 0.5f) return true;
    return FMath::Fmod(CornerElapsed, Period) < Period * 0.5f;
}

void UTerTargetInfoWidget::PaintMarkerCorners(const FGeometry& Geometry,
    FSlateWindowElementList& OutDrawElements, int32 LayerId, const FLinearColor& Tint) const
{
    const FTerTargetInfoPresentation& Settings = GetPresentation();
    if (!Settings.bAnimateCorners || MarkerPhase != ETerTargetMarkerPhase::Hold
        || CornerElapsed < 0.0f) return;
    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const double Offset = FMath::Max(0.0f, Settings.CornerStartOffset)
        * (1.0f - GetCornerProgress()) / Scale;
    const double Length = FMath::Min(FMath::Max(0.0f, Settings.CornerLength) / Scale,
        FMath::Min(ScreenBounds.GetSize().X, ScreenBounds.GetSize().Y) * 0.5);
    const double Thickness = FMath::Max(0.1f, Settings.CornerThickness) / Scale;
    FLinearColor Color = MarkerColor;
    if (MarkerMID) MarkerMID->GetVectorParameterValue(FMaterialParameterInfo(TEXT("MarkerColor")),
        Color);
    Color *= Tint;
    const FSlateBrush* Brush = FCoreStyle::Get().GetBrush("WhiteBrush");
    // 각 모서리의 두 변은 안쪽을 향하고, 중심 기준 같은 거리만큼 접근한다.
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const bool bRight = (Index & 1) != 0;
        const bool bBottom = (Index & 2) != 0;
        const FVector2D Corner(bRight ? ScreenBounds.Max.X + Offset : ScreenBounds.Min.X - Offset,
            bBottom ? ScreenBounds.Max.Y + Offset : ScreenBounds.Min.Y - Offset);
        const FVector2D Horizontal(Corner.X - (bRight ? Length : 0.0), Corner.Y - Thickness * 0.5);
        const FVector2D Vertical(Corner.X - Thickness * 0.5, Corner.Y - (bBottom ? Length : 0.0));
        FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
            Geometry.ToPaintGeometry(FVector2D(Length, Thickness),
                FSlateLayoutTransform(Horizontal)), Brush, ESlateDrawEffect::None, Color);
        FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
            Geometry.ToPaintGeometry(FVector2D(Thickness, Length),
                FSlateLayoutTransform(Vertical)), Brush, ESlateDrawEffect::None, Color);
    }
    if (!IsCornerDotVisible()) return;
    const double DotSize = FMath::Max(0.0f, Settings.CornerDotSize) / Scale;
    const double DotOffset = FMath::Max(0.0f, Settings.CornerStartOffset) / Scale;
    const FVector2D Center = ScreenBounds.GetCenter();
    const FVector2D Dots[] = { FVector2D(Center.X, ScreenBounds.Min.Y - DotOffset),
        FVector2D(Center.X, ScreenBounds.Max.Y + DotOffset),
        FVector2D(ScreenBounds.Min.X - DotOffset, Center.Y),
        FVector2D(ScreenBounds.Max.X + DotOffset, Center.Y) };
    for (const FVector2D& Position : Dots)
    {
        FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
            Geometry.ToPaintGeometry(FVector2D(DotSize),
                FSlateLayoutTransform(Position - FVector2D(DotSize * 0.5))),
            Brush, ESlateDrawEffect::None, Color);
    }
}

void UTerTargetInfoWidget::UpdateInfoReveal(float DeltaTime)
{
    UpdateInfoBorder(DeltaTime);
    if (!InfoPanel) return;
    if (bInfoFallback || IsInfoAttached() || IsHealthInfoFixed())
    {
        // 부착·고정·대체 패널은 리드라인 완료를 기다리지 않는다.
        InfoRevealPhase = EInfoRevealPhase::Complete;
    }
    if (InfoRevealPhase == EInfoRevealPhase::Waiting
        && IsLeaderReady() && InfoPanel->IsVisible())
    {
        if (!LeaderMID || !bLeaderVisible)
        {
            InfoRevealPhase = EInfoRevealPhase::Complete;
        }
        else if (LeaderElapsed >= FMath::Max(0.0f, LeaderBlinkDuration))
        {
            InfoRevealPhase = EInfoRevealPhase::Line;
            InfoRevealElapsed = 0.0f;
        }
    }
    if (InfoRevealPhase != EInfoRevealPhase::Waiting && InfoPanel->IsVisible())
    {
        InfoRevealElapsed += FMath::Max(0.0f, DeltaTime);
        while (InfoRevealPhase != EInfoRevealPhase::Complete)
        {
            const float Duration = InfoRevealPhase == EInfoRevealPhase::Line ? InfoLineDuration
                : InfoRevealPhase == EInfoRevealPhase::Box ? InfoBoxDuration : InfoBlinkDuration;
            if (InfoRevealElapsed < FMath::Max(0.0f, Duration))
            {
                break;
            }
            InfoRevealElapsed -= FMath::Max(0.0f, Duration);
            InfoRevealPhase = static_cast<EInfoRevealPhase>(
                static_cast<uint8>(InfoRevealPhase) + 1);
        }
    }
    const float Duration = InfoRevealPhase == EInfoRevealPhase::Line ? InfoLineDuration
        : InfoRevealPhase == EInfoRevealPhase::Box ? InfoBoxDuration : InfoBlinkDuration;
    const float Progress = Duration > 0.0f
        ? FMath::Clamp(InfoRevealElapsed / Duration, 0.0f, 1.0f) : 1.0f;
    InfoLineProgress = InfoRevealPhase == EInfoRevealPhase::Line ? Progress
        : InfoRevealPhase == EInfoRevealPhase::Box ? 1.0f : 0.0f;
    const bool bBoxVisible = InfoRevealPhase >= EInfoRevealPhase::Box;
    InfoPanel->SetRenderOpacity(bBoxVisible ? 1.0f : 0.0f);
    InfoPanel->SetRenderTransformPivot(FVector2D(0.0, LeaderConnectionVerticalRatio));
    InfoPanel->SetRenderScale(FVector2D(1.0,
        InfoRevealPhase == EInfoRevealPhase::Box ? FMath::Max(0.001f, Progress) : 1.0f));
    if (UPanelWidget* Panel = Cast<UPanelWidget>(InfoPanel))
    {
        const float Pulse = GetBlinkPulse(Progress);
        const float Alpha = InfoRevealPhase == EInfoRevealPhase::Complete ? 1.0f
            : InfoRevealPhase == EInfoRevealPhase::Info ? Progress * Pulse : 0.0f;
        for (UWidget* Content : Panel->GetAllChildren())
        {
            // 텍스트는 행별 복원 시계로 표시하고, 바와 아이콘은 기존 연출을 유지한다.
            if (!Cast<UTextBlock>(Content)) Content->SetRenderOpacity(Alpha);
        }
    }
}

void UTerTargetInfoWidget::UpdateInfoBorder(float DeltaTime)
{
    if (!InfoPanel || !InfoPanel->IsVisible())
    {
        bWasInfoBorderAttached = false;
        InfoBorderFadeElapsed = -1.0f;
        return;
    }
    const bool bAttached = !IsHealthInfoFixed() && !bInfoFallback && IsInfoAttached();
    // 분리된 첫 프레임에는 기존 테두리를 그대로 두고, 이후 테두리만 독립 시계로 줄인다.
    if (bAttached) InfoBorderFadeElapsed = -1.0f;
    else if (bWasInfoBorderAttached) InfoBorderFadeElapsed = 0.0f;
    else if (InfoBorderFadeElapsed >= 0.0f) InfoBorderFadeElapsed += FMath::Max(0.0f, DeltaTime);
    bWasInfoBorderAttached = bAttached;
}

float UTerTargetInfoWidget::GetInfoBorderAlpha() const
{
    if (!GetPresentation().bShowAttachedBorder || IsHealthInfoFixed()) return 0.0f;
    if (bWasInfoBorderAttached) return 1.0f;
    const float Duration = FMath::Max(0.0f, GetPresentation().AttachedBorderFadeDuration);
    if (InfoBorderFadeElapsed < 0.0f || Duration <= 0.0f) return 0.0f;
    const float Time = FMath::Clamp(InfoBorderFadeElapsed / Duration, 0.0f, 1.0f);
    return (1.0f - Time) * GetBlinkPulse(Time);
}

void UTerTargetInfoWidget::PaintInfoBorder(const FGeometry& Geometry,
    FSlateWindowElementList& OutDrawElements, int32 LayerId, const FLinearColor& Tint) const
{
    const float Alpha = GetInfoBorderAlpha();
    if (!InfoPanel || !InfoPanel->IsVisible() || Alpha <= UE_SMALL_NUMBER) return;
    const FTerTargetInfoPresentation& Settings = GetPresentation();
    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const FVector2D BorderPadding(FMath::Max(0.0f, Settings.AttachedBorderPadding) / Scale);
    const FVector2D Min = InfoPositionRatio * Geometry.GetLocalSize() - BorderPadding;
    const FVector2D Max = Min + InfoPanel->GetDesiredSize() + BorderPadding * 2.0;
    const TArray<FVector2D> Points = { Min, FVector2D(Max.X, Min.Y), Max,
        FVector2D(Min.X, Max.Y), Min };
    FLinearColor Color = LeaderMID
        ? LeaderMID->K2_GetVectorParameterValue(TEXT("MarkerColor")) : MarkerColor;
    Color *= Tint;
    Color.A *= Alpha * InfoPanel->GetRenderOpacity();
    FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geometry.ToPaintGeometry(), Points,
        ESlateDrawEffect::None, Color, true,
        FMath::Max(0.1f, Settings.AttachedBorderThickness) / Scale);
}

// --- 적 정보 행 / 시간차 문자 복원 --------------------------------------------------------------------------

void UTerTargetInfoWidget::CreateTargetInfoRows()
{
    if (InfoKind == ETerTargetInfoKind::Armor || !WidgetTree || !MarkerInfoWidgetClass) return;
    if (MarkerInfoPanel) return;
    UUserWidget* Panel = CreateWidget<UUserWidget>(GetOwningPlayer(), MarkerInfoWidgetClass);
    if (!Panel) return;
    if (UOverlay* Root = Cast<UOverlay>(WidgetTree->RootWidget))
    {
        UOverlaySlot* PanelSlot = Root->AddChildToOverlay(Panel);
        PanelSlot->SetHorizontalAlignment(HAlign_Left);
        PanelSlot->SetVerticalAlignment(VAlign_Top);
    }
    else if (UCanvasPanel* CanvasRoot = Cast<UCanvasPanel>(WidgetTree->RootWidget))
    {
        CanvasRoot->AddChildToCanvas(Panel)->SetAutoSize(true);
    }
    else return;
    // WBP의 디자인을 그대로 사용하고, 이름으로 찾은 텍스트에 데이터와 복원 연출만 적용한다.
    MarkerInfoPanel = Panel;
    MarkerInfoPanel->SetVisibility(ESlateVisibility::Hidden);
    MarkerNameText = Cast<UTextBlock>(Panel->GetWidgetFromName(TEXT("MarkerNameText")));
    TargetShieldText = Cast<UTextBlock>(Panel->GetWidgetFromName(TEXT("TargetShieldText")));
    TargetDistanceText = Cast<UTextBlock>(Panel->GetWidgetFromName(TEXT("TargetDistanceText")));
}

void UTerTargetInfoWidget::UpdateMarkerInfo(float DeltaTime)
{
    if (!MarkerInfoPanel) return;
    // 마커가 먼저 종료되어도 줄별 점멸 시계는 압축하거나 중단하지 않는다.
    if (ScanInfoDisappearElapsed >= 0.0f)
        ScanInfoDisappearElapsed += FMath::Max(0.0f, DeltaTime);
    else if (bMarkerTextStarted && (bTargetChangeAnimation
        ? MarkerTextElapsed >= FMath::Max(ScanInfoRowAppearDuration, TextRevealDuration)
            + 2.0f * FMath::Max(0.0f, ScanInfoRowAppearInterval) * 1.4f
        : MarkerPhase >= ETerTargetMarkerPhase::Shrink))
        ScanInfoDisappearElapsed = 0.0f;
    const bool bMarkerVisible = bTargetChangeAnimation
        || (MarkerPhase >= ETerTargetMarkerPhase::RoundedSquare
            && MarkerPhase < ETerTargetMarkerPhase::Settled);
    const bool bDisappearing = ScanInfoDisappearElapsed >= 0.0f
        && ScanInfoDisappearElapsed < GetScanInfoDisappearDuration();
    const bool bVisible = bTargetInfoEnabled && ScreenBounds.bIsValid
        && IsScanInfoReady()
        && (ScanInfoDisappearElapsed < 0.0f ? bMarkerVisible : bDisappearing);
    MarkerInfoPanel->SetVisibility(bVisible
        ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    if (!bVisible) return;
    // 네모 오른쪽 위 배치를 유지하며 각 줄의 점멸이 끝날 때까지 패널을 보관한다.
    MarkerInfoPanel->SetRenderTranslation(FVector2D(
        ScreenBounds.Max.X + MarkerInfoGap, ScreenBounds.Min.Y));
    MarkerInfoPanel->SetRenderOpacity(1.0f);
    // 현재 프레임의 스캔 정보 영역을 예약하여 전체/장갑 정보 패널이 함께 피하게 한다.
    const FVector2D Size = MarkerInfoPanel->GetDesiredSize();
    if (Size.X <= 0.0 || Size.Y <= 0.0) return;
    const FVector2D Min = MarkerInfoPanel->GetRenderTransform().Translation;
    ExtraAvoidanceBounds.Add(FBox2D(Min, Min + Size));
}

float UTerTargetInfoWidget::GetScanInfoRowDelay(int32 Row, int32 Seed, float Interval)
{
    FRandomStream Random(Seed);
    return FMath::Max(0, Row) * FMath::Max(0.0f, Interval) * Random.FRandRange(0.6f, 1.4f);
}

float UTerTargetInfoWidget::GetScanInfoBlinkPeriod(float Duration, float Interval)
{
    // 생성과 소멸은 같은 주기 보정을 사용한다. 호출부에서 0초 연출을 먼저 처리한다.
    return FMath::Clamp(Interval,
        FMath::Min(0.06f, Duration * 0.5f), Duration * 0.5f);
}

float UTerTargetInfoWidget::GetScanInfoRowAppearAlpha(float Age) const
{
    return GetTextAppearAlpha(Age, ScanInfoRowAppearDuration, ScanInfoAppearBlinkInterval);
}

float UTerTargetInfoWidget::GetTextAppearAlpha(float Age, float Duration, float BlinkInterval)
{
    if (Age < 0.0f) return 0.0f;
    if (Duration <= 0.0f || Age >= Duration) return 1.0f;
    const float Period = GetScanInfoBlinkPeriod(Duration, BlinkInterval);
    return FMath::Fmod(Age, Period) < Period * 0.5f ? 1.0f : 0.0f;
}

float UTerTargetInfoWidget::GetScanInfoDisappearDuration() const
{
    return FMath::Max(0.0f, ScanInfoRowDisappearDuration)
        + 2.0f * FMath::Max(0.0f, ScanInfoRowDisappearInterval) * 1.4f;
}

float UTerTargetInfoWidget::GetScanInfoRowDisappearAlpha(int32 Row, int32 Seed) const
{
    if (ScanInfoDisappearElapsed < 0.0f) return 1.0f;
    const float Duration = FMath::Max(0.0f, ScanInfoRowDisappearDuration);
    const float Delay = GetScanInfoRowDelay(Row, Seed, ScanInfoRowDisappearInterval);
    const float Age = ScanInfoDisappearElapsed - Delay;
    if (Age < 0.0f) return 1.0f;
    if (Duration <= 0.0f || Age >= Duration) return 0.0f;
    // 기본 점멸의 꺼짐 구간이 30fps에서도 잡히도록 짧은 주기를 보정한다.
    const float Period = GetScanInfoBlinkPeriod(Duration, ScanInfoDisappearBlinkInterval);
    if (FMath::Fmod(Age, Period) >= Period * 0.5f) return 0.0f;
    const UCurveFloat* Curve = MarkerAnimation == ETerTargetMarkerAnimation::CornerScan
        ? CornerScan.ScanInfoFadeCurve.Get() : nullptr;
    // 첫 주기는 충분한 밝기로 재생하고 이후 커브로 소멸한다.
    const float FadeProgress = (Age - Period) / FMath::Max(UE_SMALL_NUMBER, Duration - Period);
    return 1.0f - EvaluateScanProgress(Curve, FadeProgress);
}

FText UTerTargetInfoWidget::MakeShieldSummary(const UTerTargetInfoComponent* Target)
{
    if (!Target) return FText::GetEmpty();
    int64 Skill = 0, Hard = 0, Weak = 0;
    for (const FTerTargetArmorBinding& Armor : Target->ArmorBindings)
    {
        for (const FTerArmorShieldValue& Shield : Armor.Shields)
        {
            const int32 Count = FMath::Max(0, Shield.ShieldValue);
            if (Shield.ArmorType == ETerArmorShieldType::SkillShield) Skill += Count;
            else if (Shield.ArmorType == ETerArmorShieldType::HardShield) Hard += Count;
            else if (Shield.ArmorType == ETerArmorShieldType::WeakShield) Weak += Count;
        }
    }
    return FText::Format(NSLOCTEXT("TerTargetInfo", "ShieldSummary",
        "S{0} H{1} W{2}"),
        FText::AsNumber(Skill), FText::AsNumber(Hard), FText::AsNumber(Weak));
}

void UTerTargetInfoWidget::RefreshTargetInfoRows()
{
    if (InfoKind == ETerTargetInfoKind::Armor) return;
    const UTerTargetInfoComponent* Target = GetLockOnTarget();
    if (!Target) return;
    SetInfoText(MarkerNameText, FText::Format(NSLOCTEXT("TerTargetInfo", "NameAndHealth",
        "{0}  HP {1} / {2}"), Target->DisplayName,
        FText::AsNumber(Target->Health), FText::AsNumber(Target->MaxHealth)), 0, true);
    SetInfoText(TargetShieldText, MakeShieldSummary(Target), 1, true);
    const APawn* Player = GetOwningPlayerPawn();
    const AActor* Enemy = Target->GetOwner();
    FText Distance = NSLOCTEXT("TerTargetInfo", "UnknownDistance", "DISTANCE: -- m");
    if (Player && Enemy)
    {
        FNumberFormattingOptions Format;
        Format.MinimumFractionalDigits = 1;
        Format.MaximumFractionalDigits = 1;
        const double Meters = FVector::Distance(Player->GetActorLocation(),
            Enemy->GetActorLocation()) / 100.0;
        Distance = FText::Format(NSLOCTEXT("TerTargetInfo", "Distance", "DISTANCE: {0} m"),
            FText::AsNumber(Meters, &Format));
    }
    SetInfoText(TargetDistanceText, Distance, 2, true);
}

void UTerTargetInfoWidget::SetInfoText(UTextBlock* Text, const FText& FinalText, int32 Row,
    bool bMarkerText)
{
    if (!Text) return;
    FTerTargetTextLine* Line = nullptr;
    for (FTerTargetTextLine& Existing : TextLines)
    {
        if (Existing.Widget != Text) continue;
        Line = &Existing;
        break;
    }
    if (!Line)
    {
        Line = &TextLines.AddDefaulted_GetRef();
        Line->Widget = Text;
        Line->RevealSeed = FMath::Rand();
        Text->SetRenderOpacity(0.0f);
    }
    Line->Row = Row;
    Line->bMarkerText = bMarkerText;
    if (Line->FinalText.EqualTo(FinalText)) return;
    Line->FinalText = FinalText;
    const float Delay = bMarkerText
        ? GetScanInfoRowDelay(Row, Line->RevealSeed, ScanInfoRowAppearInterval)
        : Row * FMath::Max(0.0f, TextRowStartInterval);
    const float End = Delay + FMath::Max(0.0f, TextRevealDuration);
    const bool bStarted = bMarkerText ? bMarkerTextStarted : bTextRevealStarted;
    const float Elapsed = bMarkerText ? MarkerTextElapsed : TextRevealElapsed;
    if (!bStarted || Elapsed >= End) Text->SetText(FinalText);
}

FString UTerTargetInfoWidget::MakeScrambledText(const FString& Text, float Progress,
    const FString& Characters, int32 RevealSeed)
{
    if (Progress >= 1.0f) return Text;
    // 한글 조합과 UTF-16 이모지를 글자 경계 단위로 처리하여 잘린 문자를 만들지 않는다.
    const TSharedRef<IBreakIterator> Iterator = FBreakIterator::CreateCharacterBoundaryIterator();
    TArray<FString> Letters;
    Iterator->SetString(Text);
    int32 Start = Iterator->ResetToBeginning();
    for (int32 End = Iterator->MoveToNext(); End != INDEX_NONE; End = Iterator->MoveToNext())
    {
        Letters.Add(Text.Mid(Start, End - Start));
        Start = End;
    }
    TArray<FString> RandomLetters;
    Iterator->SetString(Characters.IsEmpty() ? FString(TEXT("?")) : Characters);
    Start = Iterator->ResetToBeginning();
    const FString Palette = Characters.IsEmpty() ? TEXT("?") : Characters;
    for (int32 End = Iterator->MoveToNext(); End != INDEX_NONE; End = Iterator->MoveToNext())
    {
        RandomLetters.Add(Palette.Mid(Start, End - Start));
        Start = End;
    }
    // 행별 시드를 고정하여 글자마다 다른 복원 시점을 주고, 복원된 자리는 다시 섞지 않는다.
    FRandomStream RevealRandom(RevealSeed);
    FString Result;
    for (int32 Index = 0; Index < Letters.Num(); ++Index)
    {
        const FString& Letter = Letters[Index];
        const float RevealAt = 0.05f + RevealRandom.FRand() * 0.9f;
        Result += Progress >= RevealAt || FChar::IsWhitespace(Letter[0])
            ? Letter : RandomLetters[FMath::RandRange(0, RandomLetters.Num() - 1)];
    }
    return Result;
}

void UTerTargetInfoWidget::ResetTextReveal()
{
    TextRevealElapsed = 0.0f;
    LastTextShuffleStep = INDEX_NONE;
    bTextRevealStarted = false;
    MarkerTextElapsed = 0.0f;
    LastMarkerTextShuffleStep = INDEX_NONE;
    bMarkerTextStarted = false;
    ScanInfoDisappearElapsed = -1.0f;
    if (MarkerInfoPanel) MarkerInfoPanel->SetVisibility(ESlateVisibility::Hidden);
    for (FTerTargetTextLine& Line : TextLines)
    {
        Line.RevealSeed = FMath::Rand();
        if (!Line.Widget) continue;
        Line.Widget->SetText(Line.FinalText);
        Line.Widget->SetRenderOpacity(0.0f);
    }
}

void UTerTargetInfoWidget::UpdateTextReveal(float DeltaTime)
{
    RefreshTargetInfoRows();
    if (!bTargetInfoEnabled) return;
    const bool bInfoReady = InfoPanel && InfoPanel->IsVisible()
        && InfoRevealPhase >= EInfoRevealPhase::Info;
    const bool bMarkerReady = MarkerInfoPanel && MarkerInfoPanel->IsVisible();
    // 네모와 리드라인의 시작 시점이 다르므로 문자 복원 시계도 독립적으로 진행한다.
    if (bInfoReady)
    {
        if (bTextRevealStarted) TextRevealElapsed += FMath::Max(0.0f, DeltaTime);
        bTextRevealStarted = true;
    }
    if (bMarkerReady)
    {
        if (bMarkerTextStarted) MarkerTextElapsed += FMath::Max(0.0f, DeltaTime);
        bMarkerTextStarted = true;
    }
    const float Interval = FMath::Max(0.01f, TextShuffleInterval);
    const int32 InfoStep = FMath::FloorToInt(TextRevealElapsed / Interval);
    const int32 MarkerStep = FMath::FloorToInt(MarkerTextElapsed / Interval);
    for (FTerTargetTextLine& Line : TextLines)
    {
        if (!Line.Widget) continue;
        if (Line.bMarkerText ? !bMarkerReady : !bInfoReady) continue;
        const float Elapsed = Line.bMarkerText ? MarkerTextElapsed : TextRevealElapsed;
        const int32 Step = Line.bMarkerText ? MarkerStep : InfoStep;
        const int32 LastStep = Line.bMarkerText ? LastMarkerTextShuffleStep : LastTextShuffleStep;
        // 스캔 정보는 줄별 랜덤 지연을 문자 복원과 생성 점멸에 함께 사용한다.
        const float Delay = Line.bMarkerText
            ? GetScanInfoRowDelay(Line.Row, Line.RevealSeed, ScanInfoRowAppearInterval)
            : Line.Row * FMath::Max(0.0f, TextRowStartInterval);
        const float Age = Elapsed - Delay;
        const float AppearAlpha = Line.bMarkerText ? GetScanInfoRowAppearAlpha(Age)
            : GetTextAppearAlpha(Age, TextAppearBlinkDuration, TextAppearBlinkInterval);
        const float DisappearAlpha = Line.bMarkerText
            ? GetScanInfoRowDisappearAlpha(Line.Row, Line.RevealSeed) : 1.0f;
        Line.Widget->SetRenderOpacity(AppearAlpha * DisappearAlpha);
        if (Age < 0.0f) continue;
        const float Duration = FMath::Max(0.0f, TextRevealDuration);
        if (Duration <= 0.0f || Age >= Duration) Line.Widget->SetText(Line.FinalText);
        else if (Step != LastStep)
        {
            Line.Widget->SetText(FText::FromString(MakeScrambledText(
                Line.FinalText.ToString(), Age / Duration,
                TextScrambleCharacters, Line.RevealSeed)));
        }
    }
    if (bInfoReady) LastTextShuffleStep = InfoStep;
    if (bMarkerReady) LastMarkerTextShuffleStep = MarkerStep;
}

float UTerTargetInfoWidget::GetLineThickness() const
{
    return FMath::Max(0.1f, MarkerThickness);
}

float UTerTargetInfoWidget::GetBlinkPulse(float Progress)
{
    // 리드라인, 정보 내용, HUD 숨김은 같은 두 번 점멸 파형을 사용한다.
    return 0.5f + 0.5f * FMath::Cos(Progress * 4.0f * UE_PI);
}

// --- 리드라인 방향 / 연결점 / 연출 --------------------------------------------------------------------------

ETerInfoLinePlacement UTerTargetInfoWidget::GetInfoLinePlacement() const
{
    return InfoKind == ETerTargetInfoKind::Armor
        ? ArmorWidgetLinePlacement : TargetWidgetLinePlacement;
}

FVector2D UTerTargetInfoWidget::GetArmorLeaderDirection() const
{
    const UTerTargetInfoWidget* Parent = ParentHUD.Get();
    const FVector2D Direction = Parent && Parent->ScreenBounds.bIsValid
        ? ScreenBounds.GetCenter() - Parent->ScreenBounds.GetCenter() : FVector2D::ZeroVector;
    // 타겟과 아머 중심이 같으면 기본 대각선 방향을 사용한다.
    return Direction.IsNearlyZero() ? FVector2D(1.0, 1.0)
        : FVector2D(FMath::Abs(Direction.X), FMath::Abs(Direction.Y));
}

void UTerTargetInfoWidget::GetLeaderPoints(const FGeometry& Geometry, float DeltaTime,
    FVector2D& Start, FVector2D& Elbow, FVector2D& End, FVector2D& Connection)
{
    const FVector2D PanelMin = InfoPositionRatio * Geometry.GetLocalSize();
    const FVector2D PanelMax = PanelMin + InfoPanel->GetDesiredSize();
    const FVector2D Center = ScreenBounds.GetCenter();
    const double GoalRatio = Center.X > (PanelMin.X + PanelMax.X) * 0.5 ? 1.0 : 0.0;
    const double GoalVerticalRatio = GetInfoLinePlacement() == ETerInfoLinePlacement::AboveLine
        ? 1.0 : 0.0;
    if (!bLeaderConnectionInitialized)
    {
        LeaderConnectionRatio = GoalRatio;
        LeaderConnectionVerticalRatio = GoalVerticalRatio;
        bLeaderConnectionInitialized = true;
    }
    const double Alpha = 1.0 - FMath::Exp(-FMath::Max(0.1f, LeaderConnectionInterpSpeed)
        * FMath::Max(0.0f, DeltaTime));
    LeaderConnectionRatio = FMath::Lerp(LeaderConnectionRatio, GoalRatio, Alpha);
    LeaderConnectionVerticalRatio = FMath::Lerp(
        LeaderConnectionVerticalRatio, GoalVerticalRatio, Alpha);
    // 연결점을 패널 가장자리 사이로 보간하며 수평선도 같은 높이를 사용한다.
    Connection = FVector2D(FMath::Lerp(PanelMin.X, PanelMax.X, LeaderConnectionRatio),
        FMath::Lerp(PanelMin.Y, PanelMax.Y, LeaderConnectionVerticalRatio));
    const FVector2D Direction = Connection - Center;
    const FVector2D HalfSize = ScreenBounds.GetSize() * 0.5;
    const double Ratio = FMath::Max(FMath::Abs(Direction.X) / FMath::Max(HalfSize.X, 1.0),
        FMath::Abs(Direction.Y) / FMath::Max(HalfSize.Y, 1.0));
    Start = Center + Direction / FMath::Max(Ratio, 1.0) * MarkerExpansion;
    const double Side = Connection.X >= Start.X ? 1.0 : -1.0;
    const double Width = FMath::Abs(Connection.X - Start.X);
    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const double HorizontalRun = FMath::Min(24.0 / Scale, Width * 0.35);
    // 대각선이 패널을 지나 되접히지 않도록 수평 길이를 제한한다.
    const double MaximumRun = FMath::Max(0.0, Width - HorizontalRun);
    double DiagonalRun = FMath::Min(FMath::Abs(Connection.Y - Start.Y), MaximumRun);
    const UTerTargetInfoWidget* Parent = ParentHUD.Get();
    if (Parent && Parent->InfoPanel
        && ArmorLeaderAngleMode == ETerLeaderAngleMode::InfoToMarkerDirection)
    {
        const FVector2D ReferenceDirection = GetArmorLeaderDirection();
        if (!ReferenceDirection.IsNearlyZero())
        {
            // 기울기의 절댓값을 사용하여 좌우 어느 쪽에서도 같은 형태로 연결한다.
            const double DesiredRun = FMath::Abs(ReferenceDirection.Y) > UE_SMALL_NUMBER
                ? FMath::Abs(Connection.Y - Start.Y) * FMath::Abs(ReferenceDirection.X)
                    / FMath::Abs(ReferenceDirection.Y)
                : MaximumRun;
            DiagonalRun = FMath::Clamp(DesiredRun, 0.0, MaximumRun);
        }
        if (!bLeaderAngleInitialized)
        {
            LeaderDiagonalRun = DiagonalRun;
            bLeaderAngleInitialized = true;
        }
        LeaderDiagonalRun = FMath::Lerp(LeaderDiagonalRun, DiagonalRun, Alpha);
        DiagonalRun = FMath::Clamp(LeaderDiagonalRun, 0.0, MaximumRun);
    }
    else
    {
        bLeaderAngleInitialized = false;
    }
    Elbow = FVector2D(Start.X + Side * DiagonalRun, Connection.Y);
    // 대각선 진입 방향을 유지하며 수평선을 패널 가장자리까지 연장한다.
    End = FVector2D(FMath::Lerp(PanelMax.X, PanelMin.X, LeaderConnectionRatio), Connection.Y);
}

void UTerTargetInfoWidget::UpdateLeader(const FGeometry& Geometry, float DeltaTime)
{
    LeaderBounds.Init();
    if (IsHealthInfoFixed() || IsInfoAttached() || bInfoFallback || !ScreenBounds.bIsValid
        || !InfoPanel || !InfoPanel->IsVisible()
        || !IsLeaderReady())
    {
        bLeaderVisible = false;
        LeaderAlpha = 0.0f;
        return;
    }
    if (bToggleAnimating && bTargetInfoEnabled && ToggleElapsed < ToggleDelay) return;
    FVector2D Start;
    FVector2D Elbow;
    FVector2D End;
    FVector2D Connection;
    GetLeaderPoints(Geometry, DeltaTime, Start, Elbow, End, Connection);
    const double PanelCenterX = (InfoPositionRatio * Geometry.GetLocalSize()).X
        + InfoPanel->GetDesiredSize().X * 0.5;
    const double LeaderSide = PanelCenterX >= ScreenBounds.GetCenter().X ? 1.0 : -1.0;
    // 패널이 있는 방향에 맞춰 각도를 검사하고 수직선은 표시한다.
    const bool bShouldShow = LeaderSide * (Connection.X - Start.X) >= 0.0;
    if (bShouldShow != bLeaderVisible)
    {
        bLeaderVisible = bShouldShow;
        LeaderStartAlpha = LeaderAlpha;
        LeaderElapsed = 0.0f;
    }
    LeaderElapsed += FMath::Max(0.0f, DeltaTime);
    const float Progress = LeaderBlinkDuration > 0.0f
        ? FMath::Clamp(LeaderElapsed / LeaderBlinkDuration, 0.0f, 1.0f) : 1.0f;
    const float GoalAlpha = bLeaderVisible ? 1.0f : 0.0f;
    const float Pulse = GetBlinkPulse(Progress);
    LeaderAlpha = FMath::Lerp(LeaderStartAlpha, GoalAlpha, Progress) * Pulse;
    if (LeaderMID)
    {
        const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
        const float Thickness = GetLineThickness();
        LeaderBounds += Start;
        LeaderBounds += Elbow;
        LeaderBounds += End;
        const FVector2D Margin((Thickness + 2.0f) / Scale);
        LeaderBounds = FBox2D(LeaderBounds.Min - Margin, LeaderBounds.Max + Margin);
        const auto SetPoint = [&](FName Name, FVector2D Point)
        {
            Point = (Point - LeaderBounds.Min) * Scale;
            LeaderMID->SetVectorParameterValue(Name, FLinearColor(Point.X, Point.Y, 0, 0));
        };
        const FVector2D Size = LeaderBounds.GetSize() * Scale;
        LeaderMID->SetVectorParameterValue(TEXT("Size"), FLinearColor(Size.X, Size.Y, 0, 0));
        // 색상은 머티리얼 값을 유지하고 위치·크기·연출 파라미터만 갱신한다.
        LeaderMID->SetScalarParameterValue(TEXT("Thickness"), Thickness);
        SetPoint(TEXT("StartPoint"), Start);
        SetPoint(TEXT("BendPoint"), Elbow);
        SetPoint(TEXT("EndPoint"), End);
    }
}
