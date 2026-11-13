#include "UI/FrontEnd/TerInventoryModuleLinkWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Character/TerCharacter.h"
#include "Character/TerPresentationMesh.h"
#include "Suget/TerSuget.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerController.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

UTerInventoryModuleLinkWidget::UTerInventoryModuleLinkWidget(
    const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
    DrawPoints.Reserve(6);
}

void UTerInventoryModuleLinkWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (!bHomeTransformCaptured)
    {
        HomeRenderTransform = GetRenderTransform();
        bHomeTransformCaptured = true;
    }
    PhaseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandlePhaseClicked);
    PhaseButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandlePhaseHovered);
    PhaseButton->OnUnhovered.AddUniqueDynamic(this, &ThisClass::HandlePhaseUnhovered);
    bIconHovered = false;
    OnSelectionChanged(bSelected || bNavigationHighlighted);
    ReplayReveal();
}

void UTerInventoryModuleLinkWidget::NativeDestruct()
{
    PhaseButton->OnClicked.RemoveDynamic(this, &ThisClass::HandlePhaseClicked);
    PhaseButton->OnHovered.RemoveDynamic(this, &ThisClass::HandlePhaseHovered);
    PhaseButton->OnUnhovered.RemoveDynamic(this, &ThisClass::HandlePhaseUnhovered);
    LeaderTarget.Reset();
    bHasProjectedTarget = false;
    bIconHovered = false;
    bNavigationHighlighted = false;
    Super::NativeDestruct();
}

void UTerInventoryModuleLinkWidget::HandlePhaseClicked()
{
    if (RevealElapsed < GetIconRevealDelay())
    {
        return;
    }
    OnPhaseRequested.Broadcast(Phase);
    OnLinkClicked.Broadcast(this);
}

void UTerInventoryModuleLinkWidget::SetLeaderTarget(USceneComponent* Component)
{
    bResolveOwnerTarget = false;
    LeaderTarget = Component;
}

void UTerInventoryModuleLinkWidget::HandlePhaseHovered()
{
    bIconHovered = true;
    OnSelectionChanged(true);
    OnLinkHovered.Broadcast(this, true);
}

void UTerInventoryModuleLinkWidget::HandlePhaseUnhovered()
{
    bIconHovered = false;
    OnSelectionChanged(bSelected || bNavigationHighlighted);
    OnLinkHovered.Broadcast(this, false);
}

void UTerInventoryModuleLinkWidget::SetSelected(bool bInSelected)
{
    if (bSelected == bInSelected)
    {
        return;
    }
    bSelected = bInSelected;
    if (bSelected)
    {
        bIconHovered = false;
    }
    // 도킹된 링크는 표시를 유지하되 전신샷용 포커스 탐색에서는 제외한다.
    PhaseButton->SetVisibility(bSelected && Phase != ETerInventoryModulePhase::Weapon
        ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Visible);
    OnSelectionChanged(bSelected || bIconHovered || bNavigationHighlighted);
    if (const TSharedPtr<SWidget> Cached = GetCachedWidget())
    {
        Cached->Invalidate(EInvalidateWidgetReason::Paint);
    }
}

UWidget* UTerInventoryModuleLinkWidget::GetNavigationFocusTarget() const
{
    return PhaseButton;
}

void UTerInventoryModuleLinkWidget::SetNavigationHighlighted(bool bHighlighted)
{
    if (bNavigationHighlighted != bHighlighted)
    {
        bNavigationHighlighted = bHighlighted;
        OnSelectionChanged(bSelected || bIconHovered || bNavigationHighlighted);
    }
}

void UTerInventoryModuleLinkWidget::ReplayReveal(bool bBlinkOnly)
{
    bBlinkOnlyReveal = bBlinkOnly;
    RevealElapsed = 0.0f;
    DecorationElapsed = bBlinkOnly ? GetDecorationDuration() : 0.0f;
    UpdateIconReveal();
    if (const TSharedPtr<SWidget> Cached = GetCachedWidget())
    {
        Cached->Invalidate(EInvalidateWidgetReason::Paint);
    }
}

void UTerInventoryModuleLinkWidget::SetDecorationsVisible(bool bVisible)
{
    if (bDecorationsVisible == bVisible)
    {
        return;
    }
    bDecorationsVisible = bVisible;
    // 복귀 블링크는 완성된 선·코너를 유지하며 아이콘과 같은 시간축을 사용한다.
    if (bVisible)
    {
        DecorationElapsed = bBlinkOnlyReveal ? GetDecorationDuration()
            : FMath::Max(0.0f, RevealStartDelay) - FMath::Max(0.0f, DecorationReplayDelay);
    }
    if (const TSharedPtr<SWidget> Cached = GetCachedWidget())
    {
        Cached->Invalidate(EInvalidateWidgetReason::Paint);
    }
}

FWidgetTransform UTerInventoryModuleLinkWidget::GetDockRenderTransform(
    UWidget* Destination, const FTerInventoryModuleDockFrame& Frame) const
{
    FWidgetTransform Result = HomeRenderTransform;
    if (!Destination || !GetParent() || Frame.Progress <= 0.0f)
    {
        return Result;
    }
    const FGeometry ParentGeometry = GetParent()->GetCachedGeometry();
    const FGeometry& LinkGeometry = GetCachedGeometry();
    const FGeometry& DockGeometry = Destination->GetCachedGeometry();
    if (DockGeometry.GetLocalSize().IsNearlyZero() || LinkGeometry.GetLocalSize().IsNearlyZero())
    {
        return GetRenderTransform();
    }
    const auto LinkToParent = Concatenate(LinkGeometry.GetAccumulatedLayoutTransform(),
        Inverse(ParentGeometry.GetAccumulatedLayoutTransform()));
    const FVector2f Pivot = FVector2f(GetRenderTransformPivot()) * FVector2f(LinkGeometry.GetLocalSize());
    const FVector2D Goal = ParentGeometry.AbsoluteToLocal(
        DockGeometry.LocalToAbsolute(Frame.DestinationOffset));
    const FVector2D HomeOrigin(TransformPoint(LinkToParent,
        Pivot + TransformPoint(HomeRenderTransform.ToSlateRenderTransform(), -Pivot)));

    // --- 이전 프레임 렌더 위치 대신 레이아웃 원점과 현재 스케일의 피벗을 사용한다.
    Result.Scale = HomeRenderTransform.Scale * Frame.ScaleMultiplier;
    Result.Translation = FVector2D::ZeroVector;
    const FVector2D ScaledOrigin(TransformPoint(LinkToParent,
        Pivot + TransformPoint(Result.ToSlateRenderTransform(), -Pivot)));
    Result.Translation = (FMath::Lerp(HomeOrigin, Goal, Frame.Progress) - ScaledOrigin)
        / LinkToParent.GetScale();
    return Result;
}

float UTerInventoryModuleLinkWidget::GetRevealDuration() const
{
    return GetIconRevealDelay() + FMath::Max(0.0f, IconBlinkDuration);
}

float UTerInventoryModuleLinkWidget::GetIconRevealDelay() const
{
    return bBlinkOnlyReveal ? FMath::Max(0.0f, ReturnIconDelay)
        : FMath::Max(0.0f, RevealStartDelay) + FMath::Max(0.0f, IconDelay);
}

float UTerInventoryModuleLinkWidget::GetDecorationDuration() const
{
    return FMath::Max(0.0f, RevealStartDelay) + FMath::Max(0.0f, LeaderDuration)
        + FMath::Max(0.0f, CornerDelay) + UTerUIEffectLibrary::GetCornerScanAppearDuration(CornerScan);
}

float UTerInventoryModuleLinkWidget::GetIconOpacity(float AnimationTime) const
{
    // 복귀는 ReturnIconDelay만, 최초 진입은 전체 시작 대기와 IconDelay를 합산한다.
    const float Time = AnimationTime - GetIconRevealDelay();
    if (Time < 0.0f)
    {
        return 0.0f;
    }
    if (IconBlinkDuration <= 0.0f || Time >= IconBlinkDuration
        || FMath::IsNearlyEqual(Time, IconBlinkDuration, UE_KINDA_SMALL_NUMBER))
    {
        return 1.0f;
    }
    const float Progress = FMath::Clamp(Time / IconBlinkDuration, 0.0f, 1.0f);
    if (IconBlinkCurve)
    {
        return FMath::Clamp(IconBlinkCurve->GetFloatValue(Progress), 0.0f, 1.0f);
    }
    return UTerUIEffectLibrary::GetToggleBlink(Progress, IconBlinkCount);
}

void UTerInventoryModuleLinkWidget::UpdateIconReveal()
{
    const float Opacity = GetIconOpacity(RevealElapsed);
    if (PhaseIcon && PhaseIcon->GetRenderOpacity() != Opacity)
    {
        PhaseIcon->SetRenderOpacity(Opacity);
    }
}

USceneComponent* UTerInventoryModuleLinkWidget::ResolveTarget() const
{
    if (!bResolveOwnerTarget)
    {
        return LeaderTarget.Get();
    }
    const APlayerController* Player = GetOwningPlayer();
    if (Phase == ETerInventoryModulePhase::Suget)
    {
        const ATerPlayerController* TerPlayer = Cast<ATerPlayerController>(Player);
        const ATerSuget* Suget = TerPlayer ? TerPlayer->GetActiveSuget() : nullptr;
        return IsValid(Suget) ? Suget->GetSugetMesh() : nullptr;
    }
    const ATerCharacter* Character = Player ? Cast<ATerCharacter>(Player->GetPawn()) : nullptr;
    if (!Character)
    {
        return nullptr;
    }
    if (Phase == ETerInventoryModulePhase::Weapon || Phase == ETerInventoryModulePhase::Burst)
    {
        const UTerWeaponPresentationComponent* Weapon = Character->GetWeaponPresentationComponent();
        return Weapon ? Weapon->GetPresentedMesh(WeaponSlot) : nullptr;
    }
    return TerPresentationMesh::FindWithSocket(Character, TargetSocket);
}

bool UTerInventoryModuleLinkWidget::ProjectTarget(FVector2D& AbsolutePosition) const
{
    USceneComponent* Target = ResolveTarget();
    APlayerController* Player = GetOwningPlayer();
    if (!IsValid(Target) || !Target->IsVisible() || !Player
        || (!TargetSocket.IsNone() && !Target->DoesSocketExist(TargetSocket)))
    {
        return false;
    }
    const FVector Location = Target->GetSocketTransform(TargetSocket).TransformPosition(TargetOffset);
    FVector2D ScreenPosition;
    if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(
        Player, Location, ScreenPosition, true))
    {
        return false;
    }
    const FGeometry ScreenGeometry = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(Player);
    AbsolutePosition = ScreenGeometry.LocalToAbsolute(ScreenPosition);
    return true;
}

void UTerInventoryModuleLinkWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    if (!IsVisible())
    {
        return;
    }
    // 전체 대기 중에는 대상 투영도 수행하지 않는다. 완료한 아이콘 setter는 반복하지 않는다.
    const float PreviousElapsed = RevealElapsed;
    const float NewElapsed = FMath::Min(RevealElapsed + DeltaTime, GetRevealDuration());
    RevealElapsed = NewElapsed;
    if (NewElapsed != PreviousElapsed)
    {
        UpdateIconReveal();
    }
    const float PreviousDecorationElapsed = DecorationElapsed;
    if (bDecorationsVisible)
    {
        DecorationElapsed = FMath::Min(DecorationElapsed + DeltaTime, GetDecorationDuration());
    }
    FVector2D NewPosition = FVector2D::ZeroVector;
    const bool bRevealReady = !bBlinkOnlyReveal || RevealElapsed >= GetIconRevealDelay();
    const bool bProjected = bRevealReady && DecorationElapsed >= FMath::Max(0.0f, RevealStartDelay)
        && bDecorationsVisible && LeaderThickness > 0.0f && ProjectTarget(NewPosition);
    const bool bChanged = NewElapsed != PreviousElapsed
        || DecorationElapsed != PreviousDecorationElapsed || bProjected != bHasProjectedTarget
        || (bProjected && !NewPosition.Equals(LeaderAbsolutePosition, 0.01));
    bHasProjectedTarget = bProjected;
    if (bProjected)
    {
        LeaderAbsolutePosition = NewPosition;
    }
    if (bChanged)
    {
        if (const TSharedPtr<SWidget> Cached = GetCachedWidget())
        {
            Cached->Invalidate(EInvalidateWidgetReason::Paint);
        }
    }
}

int32 UTerInventoryModuleLinkWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
    const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
    const FWidgetStyle& Style, bool bParentEnabled) const
{
    const int32 LastLayer = Super::NativePaint(Args, Geometry, CullingRect, DrawElements,
        LayerId, Style, bParentEnabled);
    if (!bDecorationsVisible) return LastLayer;
    const float RevealOpacity = bBlinkOnlyReveal
        ? GetIconOpacity(RevealElapsed) : 1.0f;
    if (RevealOpacity <= 0.0f) return LastLayer;
    const float AnimationTime = (IsDesignTime() ? GetDecorationDuration() : DecorationElapsed)
        - FMath::Max(0.0f, RevealStartDelay);
    if (AnimationTime < 0.0f)
    {
        return LastLayer;
    }
    if (!PhaseButton || PhaseButton->GetCachedGeometry().GetLocalSize().IsNearlyZero())
    {
        return LastLayer;
    }
    const FGeometry Icon = PhaseButton->GetCachedGeometry();
    const FGeometry TickGeometry = GetTickSpaceGeometry();
    const FVector2D Min = TickGeometry.AbsoluteToLocal(Icon.LocalToAbsolute(FVector2D::ZeroVector))
        - FVector2D(FMath::Max(0.0f, CornerPadding));
    const FVector2D Max = TickGeometry.AbsoluteToLocal(Icon.LocalToAbsolute(Icon.GetLocalSize()))
        + FVector2D(FMath::Max(0.0f, CornerPadding));
    FLinearColor Color = (bSelected ? SelectedColor : InactiveColor)
        * Style.GetColorAndOpacityTint();
    Color.A *= RevealOpacity;
    const int32 PaintLayer = LastLayer + 1;
    if (bHasProjectedTarget)
    {
        // 화면 투영은 Tick의 데스크톱 절대 좌표다. Paint의 창 좌표와 섞지 않고 로컬로 변환한다.
        const FVector2D Start = TickGeometry.AbsoluteToLocal(LeaderAbsolutePosition);
        const float Progress = UTerUIEffectLibrary::EvaluateTimedProgress(
            LeaderGrowthCurve, AnimationTime, LeaderDuration);
        UTerUIEffectLibrary::MakeBoxLeaderLine(DrawElements, PaintLayer, Geometry, Start, Min, Max,
            LeaderElbowLength, Progress, Color, LeaderThickness, DrawPoints);
    }
    if (CornerThickness <= 0.0f)
    {
        return PaintLayer;
    }
    // 리드라인 완료 + 대기 후 타겟 인포와 같은 생성 연출을 재생한다. 소멸 없이 ㄱ자를 유지한다.
    const float CornerTime = AnimationTime - FMath::Max(0.0f, LeaderDuration)
        - FMath::Max(0.0f, CornerDelay);
    if (CornerTime >= 0.0f)
    {
        const FBox2D Bounds(Min, Max);
        UTerUIEffectLibrary::MakeCornerScan(DrawElements, PaintLayer, Geometry, Bounds, Bounds,
            CornerScan, CornerTime, Color, CornerThickness, DrawPoints);
    }
    return PaintLayer;
}
