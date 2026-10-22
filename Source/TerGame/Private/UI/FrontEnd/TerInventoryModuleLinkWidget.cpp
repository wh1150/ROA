#include "UI/FrontEnd/TerInventoryModuleLinkWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Character/TerCharacter.h"
#include "Character/TerPresentationMesh.h"
#include "Companion/TerSuget.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerController.h"
#include "Rendering/DrawElementTypes.h"

UTerInventoryModuleLinkWidget::UTerInventoryModuleLinkWidget(
    const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
    DrawPoints.Reserve(3);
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
    ReplayReveal();
}

void UTerInventoryModuleLinkWidget::NativeDestruct()
{
    PhaseButton->OnClicked.RemoveDynamic(this, &ThisClass::HandlePhaseClicked);
    LeaderTarget.Reset();
    bHasProjectedTarget = false;
    Super::NativeDestruct();
}

void UTerInventoryModuleLinkWidget::HandlePhaseClicked()
{
    if (RevealElapsed < FMath::Max(0.0f, RevealStartDelay)
        + FMath::Max(0.0f, LeaderDuration) + FMath::Max(0.0f, IconDelay))
    {
        return;
    }
    OnPhaseRequested.Broadcast(Phase);
}

void UTerInventoryModuleLinkWidget::SetLeaderTarget(USceneComponent* Component)
{
    bResolveOwnerTarget = false;
    LeaderTarget = Component;
}

void UTerInventoryModuleLinkWidget::SetSelected(bool bInSelected)
{
    if (bSelected == bInSelected)
    {
        return;
    }
    bSelected = bInSelected;
    OnSelectionChanged(bSelected);
    if (const TSharedPtr<SWidget> Cached = GetCachedWidget())
    {
        Cached->Invalidate(EInvalidateWidgetReason::Paint);
    }
}

void UTerInventoryModuleLinkWidget::ReplayReveal()
{
    RevealElapsed = 0.0f;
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
    if (bVisible)
    {
        ReplayReveal();
        return;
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
    const FVector2D Goal = ParentGeometry.AbsoluteToLocal(
        Destination->GetCachedGeometry().LocalToAbsolute(FVector2D::ZeroVector));
    const FVector2D Current = ParentGeometry.AbsoluteToLocal(
        GetCachedGeometry().LocalToAbsolute(FVector2D::ZeroVector));
    const FVector2D GoalTranslation = Goal - Current + GetRenderTransform().Translation;
    Result.Translation = FMath::Lerp(HomeRenderTransform.Translation, GoalTranslation, Frame.Progress);
    Result.Scale = HomeRenderTransform.Scale * Frame.ScaleMultiplier;
    return Result;
}

float UTerInventoryModuleLinkWidget::GetRevealDuration() const
{
    const float CornerEnd = FMath::Max(0.0f, CornerDelay)
        + 3.0f * FMath::Max(0.0f, CornerStagger) + FMath::Max(0.0f, CornerDuration);
    const float IconEnd = FMath::Max(0.0f, IconDelay) + FMath::Max(0.0f, IconBlinkDuration);
    return FMath::Max(0.0f, RevealStartDelay) + FMath::Max(0.0f, LeaderDuration)
        + FMath::Max(CornerEnd, IconEnd);
}

float UTerInventoryModuleLinkWidget::EvaluateGrowth(const UCurveFloat* Curve,
    float Time, float Duration)
{
    if (Time < 0.0f)
    {
        return 0.0f;
    }
    if (Duration <= 0.0f || Time >= Duration
        || FMath::IsNearlyEqual(Time, Duration, UE_KINDA_SMALL_NUMBER))
    {
        return 1.0f;
    }
    const float Progress = FMath::Clamp(Time / Duration, 0.0f, 1.0f);
    return Curve ? FMath::Clamp(Curve->GetFloatValue(Progress), 0.0f, 1.0f) : Progress;
}

float UTerInventoryModuleLinkWidget::GetIconOpacity(float AnimationTime) const
{
    const float Time = AnimationTime - FMath::Max(0.0f, LeaderDuration)
        - FMath::Max(0.0f, IconDelay);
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
    const float Cycle = FMath::Frac(Progress * FMath::Max(1, IconBlinkCount));
    return Cycle < 0.5f ? 1.0f : 0.0f;
}

void UTerInventoryModuleLinkWidget::UpdateIconReveal()
{
    const float Opacity = GetIconOpacity(RevealElapsed - FMath::Max(0.0f, RevealStartDelay));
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
    if (Phase == ETerInventoryModulePhase::Weapon)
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
    FVector2D NewPosition = FVector2D::ZeroVector;
    const bool bProjected = NewElapsed >= FMath::Max(0.0f, RevealStartDelay)
        && bDecorationsVisible && LeaderThickness > 0.0f && ProjectTarget(NewPosition);
    const bool bChanged = NewElapsed != PreviousElapsed || bProjected != bHasProjectedTarget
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
    const float AnimationTime = (IsDesignTime() ? GetRevealDuration() : RevealElapsed)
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
    const FLinearColor Color = (bSelected ? SelectedColor : InactiveColor)
        * Style.GetColorAndOpacityTint();
    const int32 PaintLayer = LastLayer + 1;
    if (bHasProjectedTarget && LeaderThickness > 0.0f)
    {
        // 화면 투영은 Tick의 데스크톱 절대 좌표다. Paint의 창 좌표와 섞지 않고 로컬로 변환한다.
        const FVector2D Start = TickGeometry.AbsoluteToLocal(LeaderAbsolutePosition);
        const double Direction = Start.X <= (Min.X + Max.X) * 0.5 ? 1.0 : -1.0;
        const FVector2D End(Direction > 0.0 ? Min.X : Max.X, (Min.Y + Max.Y) * 0.5);
        const FVector2D Elbow(End.X - Direction * FMath::Min(FMath::Max(0.0f, LeaderElbowLength),
            FMath::Abs(End.X - Start.X)), End.Y);
        const float Progress = EvaluateGrowth(LeaderGrowthCurve, AnimationTime, LeaderDuration);
        const double FirstLength = FVector2D::Distance(Start, Elbow);
        const double SecondLength = FVector2D::Distance(Elbow, End);
        const double Distance = (FirstLength + SecondLength) * Progress;
        DrawPoints.Reset();
        DrawPoints.Add(Start);
        if (Distance < FirstLength && FirstLength > UE_SMALL_NUMBER)
        {
            DrawPoints.Add(FMath::Lerp(Start, Elbow, Distance / FirstLength));
        }
        else
        {
            DrawPoints.Add(Elbow);
            DrawPoints.Add(SecondLength > UE_SMALL_NUMBER
                ? FMath::Lerp(Elbow, End, (Distance - FirstLength) / SecondLength) : End);
        }
        FSlateDrawElement::MakeLines(DrawElements, PaintLayer, Geometry.ToPaintGeometry(),
            DrawPoints, ESlateDrawEffect::None, Color, true, LeaderThickness);
    }
    if (CornerThickness <= 0.0f)
    {
        return PaintLayer;
    }
    const FVector2D Corners[] = {Min, FVector2D(Max.X, Min.Y), Max, FVector2D(Min.X, Max.Y)};
    const FVector2D Directions[] = {FVector2D(1, 0), FVector2D(0, 1),
        FVector2D(-1, 0), FVector2D(0, -1)};
    const double Length = FMath::Min(FMath::Max(0.0f, CornerLength),
        static_cast<float>((Max - Min).GetMin() * 0.5));
    // 코너별 시작 시각만 다르게 계산한다. 최종 상태에서도 타이머/완료 콜백은 누적되지 않는다.
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const float Time = AnimationTime - FMath::Max(0.0f, LeaderDuration)
            - FMath::Max(0.0f, CornerDelay) - Index * FMath::Max(0.0f, CornerStagger);
        if (Time < 0.0f)
        {
            continue;
        }
        const double Progress = EvaluateGrowth(CornerGrowthCurve, Time, CornerDuration);
        const FVector2D Corner = Corners[Index];
        DrawPoints.Reset();
        DrawPoints.Add(Corner - Directions[(Index + 3) % 4] * Length * Progress);
        DrawPoints.Add(Corner);
        DrawPoints.Add(Corner + Directions[Index] * Length * Progress);
        FSlateDrawElement::MakeLines(DrawElements, PaintLayer, Geometry.ToPaintGeometry(),
            DrawPoints, ESlateDrawEffect::None, Color, true, CornerThickness);
    }
    return PaintLayer;
}
