#include "UI/TargetInfo/TerTargetInfoWidget.h"

#include "UI/TargetInfo/TerTargetInfoComponent.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/Border.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/MeshComponent.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Curves/CurveFloat.h"
#include "EnhancedInputComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElementTypes.h"
#include "UObject/ConstructorHelpers.h"

UTerTargetInfoWidget::UTerTargetInfoWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> DefaultLeaderMaterial(
        TEXT("/Game/Ter/UI/TargetInfo/M_TargetInfoLeader.M_TargetInfoLeader"));
    LeaderMaterial = DefaultLeaderMaterial.Object;
}

void UTerTargetInfoWidget::SetLockOnTarget(UTerTargetInfoComponent* NewTarget)
{
    if (!IsValid(NewTarget))
    {
        NewTarget = nullptr;
    }
    if (UTerTargetInfoComponent* PreviousTarget = GetLockOnTarget())
    {
        PreviousTarget->OnInfoChanged.RemoveDynamic(this, &ThisClass::HandleInfoChanged);
    }
    LockOnTarget = NewTarget;
    ScreenBounds.Init();
    bHasInfoPosition = false;
    ResetMarkerAnimation();
    if (NewTarget)
    {
        NewTarget->OnInfoChanged.AddUniqueDynamic(this, &ThisClass::HandleInfoChanged);
    }
    HandleInfoChanged();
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
    if (!IsValid(Widget))
    {
        return;
    }
    // The information panel must not become its own obstacle through a child registration.
    for (UWidget* Parent = Widget; Parent; Parent = Parent->GetParent())
    {
        if (Parent == this || Parent == InfoPanel)
        {
            return;
        }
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
}

void UTerTargetInfoWidget::SetTargetInfoEnabled(bool bEnabled)
{
    if (bEnabled && !bTargetInfoEnabled)
    {
        // Reopening shows a dot and restarts only the leader's reveal, never the completed intro.
        ResetMarkerAnimation();
    }
    bTargetInfoEnabled = bEnabled;
    SetVisibility(bEnabled ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
}

void UTerTargetInfoWidget::ResetMarkerAnimation()
{
    MarkerPhase = !GetLockOnTarget() ? ETerTargetMarkerPhase::None
        : bHasPlayedIntro ? ETerTargetMarkerPhase::Settled : ETerTargetMarkerPhase::Dot;
    MarkerElapsed = 0.0f;
    MarkerExpansion = 0.0f;
    bLeaderVisible = false;
    LeaderElapsed = 0.0f;
    LeaderStartAlpha = 0.0f;
    LeaderAlpha = 0.0f;
    LeaderBounds.Init();
}

void UTerTargetInfoWidget::ToggleTargetInfo()
{
    SetTargetInfoEnabled(!bTargetInfoEnabled);
}

void UTerTargetInfoWidget::NativeConstruct()
{
    Super::NativeConstruct();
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
    APlayerController* Player = GetOwningPlayer();
    if (!ToggleInputComponent && Player && Player->IsLocalController() && ToggleInputAction)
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
    }
    HandleInfoChanged();
}

void UTerTargetInfoWidget::NativeDestruct()
{
    if (APlayerController* Player = ToggleInputPlayer.Get())
    {
        Player->PopInputComponent(ToggleInputComponent);
    }
    ToggleInputComponent = nullptr;
    ToggleInputPlayer.Reset();
    if (UTerTargetInfoComponent* Target = GetLockOnTarget())
    {
        Target->OnInfoChanged.RemoveDynamic(this, &ThisClass::HandleInfoChanged);
    }
    Super::NativeDestruct();
}

void UTerTargetInfoWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    UpdateScreenBounds(MyGeometry);
    UpdateMarker(MyGeometry, InDeltaTime);
    UpdateInfoPlacement(MyGeometry, InDeltaTime);
    UpdateLeader(MyGeometry, InDeltaTime);
}

void UTerTargetInfoWidget::UpdateLeader(const FGeometry& Geometry, float DeltaTime)
{
    LeaderBounds.Init();
    if (!ScreenBounds.bIsValid || !InfoPanel || !InfoPanel->IsVisible()
        || MarkerPhase < ETerTargetMarkerPhase::Hold)
    {
        bLeaderVisible = false;
        LeaderAlpha = 0.0f;
        return;
    }
    FVector2D Start;
    FVector2D Elbow;
    FVector2D End;
    GetLeaderPoints(Geometry, Start, Elbow, End);
    const double PanelCenterX = (InfoPositionRatio * Geometry.GetLocalSize()).X
        + InfoPanel->GetDesiredSize().X * 0.5;
    const double LeaderSide = PanelCenterX >= ScreenBounds.GetCenter().X ? 1.0 : -1.0;
    // Mirror the angle test on the current panel side. Vertical (90 degrees) stays visible.
    const bool bShouldShow = LeaderSide * (End.X - Start.X) >= 0.0;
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
    const float Pulse = 0.5f + 0.5f * FMath::Cos(Progress * 4.0f * UE_PI);
    LeaderAlpha = FMath::Lerp(LeaderStartAlpha, GoalAlpha, Progress) * Pulse;
    if (LeaderMID)
    {
        const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
        const float Thickness = FMath::Max(1.0f, MarkerThickness);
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
        LeaderMID->SetVectorParameterValue(TEXT("MarkerColor"), MarkerColor);
        LeaderMID->SetScalarParameterValue(TEXT("Thickness"), Thickness);
        SetPoint(TEXT("StartPoint"), Start);
        SetPoint(TEXT("BendPoint"), Elbow);
        SetPoint(TEXT("EndPoint"), End);
    }
}

void UTerTargetInfoWidget::GetLeaderPoints(const FGeometry& Geometry, FVector2D& Start,
    FVector2D& Elbow, FVector2D& End) const
{
    const FVector2D PanelMin = InfoPositionRatio * Geometry.GetLocalSize();
    const FVector2D PanelMax = PanelMin + InfoPanel->GetDesiredSize();
    const FVector2D Center = ScreenBounds.GetCenter();
    const FVector2D Corners[] = { PanelMin, FVector2D(PanelMax.X, PanelMin.Y),
        PanelMax, FVector2D(PanelMin.X, PanelMax.Y) };
    End = Corners[0];
    for (const FVector2D& Corner : Corners)
    {
        if (FVector2D::DistSquared(Center, Corner) < FVector2D::DistSquared(Center, End))
        {
            End = Corner;
        }
    }
    const FVector2D Direction = End - Center;
    const FVector2D HalfSize = ScreenBounds.GetSize() * 0.5;
    const double Ratio = FMath::Max(FMath::Abs(Direction.X) / FMath::Max(HalfSize.X, 1.0),
        FMath::Abs(Direction.Y) / FMath::Max(HalfSize.Y, 1.0));
    Start = Center + Direction / FMath::Max(Ratio, 1.0) * MarkerExpansion;
    const double Side = End.X >= Start.X ? 1.0 : -1.0;
    const double Width = FMath::Abs(End.X - Start.X);
    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const double HorizontalRun = FMath::Min(24.0 / Scale, Width * 0.35);
    // Steepen the diagonal instead of overshooting and folding back into the panel.
    const double DiagonalRun = FMath::Min(FMath::Abs(End.Y - Start.Y), Width - HorizontalRun);
    Elbow = FVector2D(Start.X + Side * DiagonalRun, End.Y);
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
    // A widget owns its clock and MID. Subsequent reveals start directly from the settled dot.
    MarkerElapsed += FMath::Max(0.0f, DeltaTime);
    while (MarkerPhase != ETerTargetMarkerPhase::Settled
        && MarkerPhase != ETerTargetMarkerPhase::None)
    {
        const float Duration = MarkerPhase == ETerTargetMarkerPhase::Hold
            ? FMath::Max(0.0f, MarkerHoldDuration)
            : MarkerPhase == ETerTargetMarkerPhase::Shrink
                ? FMath::Max(0.0f, MarkerShrinkDuration) : FMath::Max(0.0f, MarkerStageDuration);
        if (MarkerElapsed < Duration)
        {
            break;
        }
        MarkerElapsed -= Duration;
        MarkerPhase = static_cast<ETerTargetMarkerPhase>(static_cast<uint8>(MarkerPhase) + 1);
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
        // Reverse the morph before reducing size: square, rounded square, circle, then dot.
        Corner = FMath::Clamp(Progress * 3.0f, 0.0f, 1.0f);
        Shape = 1.0f - FMath::Clamp(Progress * 3.0f - 1.0f, 0.0f, 1.0f);
    }
    if (MarkerMID && ScreenBounds.bIsValid)
    {
        const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
        const FVector2D Pixels = ScreenBounds.GetSize() * Scale;
        MarkerMID->SetVectorParameterValue(TEXT("Size"), FLinearColor(Pixels.X, Pixels.Y, 0, 0));
        MarkerMID->SetVectorParameterValue(TEXT("MarkerColor"), MarkerColor);
        MarkerMID->SetScalarParameterValue(TEXT("Thickness"), FMath::Max(1.0f, MarkerThickness));
        MarkerMID->SetScalarParameterValue(TEXT("Expansion"), MarkerExpansion);
        MarkerMID->SetScalarParameterValue(TEXT("Shape"), Shape);
        MarkerMID->SetScalarParameterValue(TEXT("Corner"), Corner);
    }
}

void UTerTargetInfoWidget::UpdateScreenBounds(const FGeometry& Geometry)
{
    ScreenBounds.Init();
    PlayerScreenBounds.Init();
    ExtraAvoidanceBounds.Reset();
    AvoidanceActors.RemoveAll([](const auto& Actor) { return !Actor.IsValid(); });
    AvoidanceWidgets.RemoveAll([](const auto& Widget) { return !Widget.IsValid(); });
    UTerTargetInfoComponent* Target = GetLockOnTarget();
    APlayerController* Player = GetOwningPlayer();
    if (!Target || !Player || Geometry.GetLocalSize().IsNearlyZero())
    {
        return;
    }

    FBox WorldBounds(ForceInit);
    for (UMeshComponent* Mesh : Target->GetTrackedMeshes())
    {
        if (Mesh->IsRegistered() && Mesh->IsVisible())
        {
            WorldBounds += Mesh->Bounds.GetBox();
        }
    }
    if (!WorldBounds.IsValid)
    {
        return;
    }

    const FGeometry PlayerGeometry = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(Player);
    const float Scale = UWidgetLayoutLibrary::GetViewportScale(this);
    const auto ProjectBounds = [&](const FBox& Bounds, bool bAllowPartial)
    {
        FBox2D Projected(ForceInit);
        if (!Bounds.IsValid)
        {
            return Projected;
        }
        for (int32 Corner = 0; Corner < 8; ++Corner)
        {
            const FVector Point(
                (Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
                (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y,
                (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
            FVector2D Pixels;
            if (!Player->ProjectWorldLocationToScreen(Point, Pixels, true))
            {
                if (!bAllowPartial)
                {
                    return FBox2D(ForceInit);
                }
                continue;
            }
            const FVector2D Absolute = PlayerGeometry.LocalToAbsolute(Pixels / Scale);
            Projected += Geometry.AbsoluteToLocal(Absolute);
        }
        return Projected;
    };
    ScreenBounds = ProjectBounds(WorldBounds, false);

    // The local pawn's visible meshes are also protected; capsules and effects are not included.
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
        PlayerScreenBounds = ProjectBounds(PawnBounds, true);
    }

    for (const TWeakObjectPtr<AActor>& Entry : AvoidanceActors)
    {
        AActor* Actor = Entry.Get();
        if (Actor->IsHidden() || Actor->GetWorld() != GetWorld()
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
        const FBox2D Bounds = ProjectBounds(ActorBounds, true);
        if (Bounds.bIsValid)
        {
            ExtraAvoidanceBounds.Add(Bounds);
        }
    }

    const TSharedPtr<SWidget> HUDSlate = GetCachedWidget();
    const TSharedPtr<SWindow> HUDWindow = HUDSlate.IsValid()
        ? FSlateApplication::Get().FindWidgetWindow(HUDSlate.ToSharedRef()) : nullptr;
    for (const TWeakObjectPtr<UWidget>& Entry : AvoidanceWidgets)
    {
        UWidget* Widget = Entry.Get();
        const TSharedPtr<SWidget> SlateWidget = Widget->GetCachedWidget();
        if (!SlateWidget.IsValid() || !HUDWindow.IsValid()
            || FSlateApplication::Get().FindWidgetWindow(SlateWidget.ToSharedRef()) != HUDWindow)
        {
            continue;
        }
        // Check ancestors too: a visible child inside a hidden menu is not an obstacle.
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
        if (!bVisible || Size.X <= 0.0 || Size.Y <= 0.0)
        {
            continue;
        }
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

void UTerTargetInfoWidget::UpdateInfoPlacement(const FGeometry& Geometry, float DeltaTime)
{
    if (!InfoPanel)
    {
        return;
    }
    InfoPanel->SetVisibility(ESlateVisibility::Hidden);
    UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(InfoPanel->Slot);
    if (!ScreenBounds.bIsValid || !CanvasSlot)
    {
        return;
    }

    const FVector2D HUDSize = Geometry.GetLocalSize();
    const FVector2D PanelSize = InfoPanel->GetDesiredSize();
    if (PanelSize.IsNearlyZero())
    {
        return;
    }
    const float SafeTop = HUDSize.Y * FMath::Clamp(TopExcludedRatio, 0.0f, 0.45f);
    const float SafeBottom = HUDSize.Y * (1.0f - FMath::Clamp(BottomExcludedRatio, 0.0f, 0.45f));
    if (ScreenBounds.Max.X <= 0.0f || ScreenBounds.Min.X >= HUDSize.X
        || ScreenBounds.Max.Y <= 0.0f || ScreenBounds.Min.Y >= HUDSize.Y
        || PanelSize.X > HUDSize.X || PanelSize.Y > SafeBottom - SafeTop)
    {
        return;
    }

    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const float Gap = FMath::Max(0.0f, InfoGap) / Scale;
    const FBox2D TargetAvoidBounds(ScreenBounds.Min - FVector2D(Gap),
        ScreenBounds.Max + FVector2D(Gap));
    TArray<FBox2D> Obstacles = { TargetAvoidBounds };
    if (PlayerScreenBounds.bIsValid)
    {
        Obstacles.Add(FBox2D(PlayerScreenBounds.Min - FVector2D(Gap),
            PlayerScreenBounds.Max + FVector2D(Gap)));
    }
    for (const FBox2D& Bounds : ExtraAvoidanceBounds)
    {
        Obstacles.Add(FBox2D(Bounds.Min - FVector2D(Gap), Bounds.Max + FVector2D(Gap)));
    }
    const auto ClampPosition = [&](FVector2D Position)
    {
        Position.X = FMath::Clamp(Position.X, 0.0, HUDSize.X - PanelSize.X);
        Position.Y = FMath::Clamp(Position.Y, double(SafeTop), SafeBottom - PanelSize.Y);
        return Position;
    };
    const auto IsAreaClear = [&](const FVector2D& Min, const FVector2D& Max)
    {
        for (const FBox2D& Obstacle : Obstacles)
        {
            if (Max.X > Obstacle.Min.X && Min.X < Obstacle.Max.X
                && Max.Y > Obstacle.Min.Y && Min.Y < Obstacle.Max.Y)
            {
                return false;
            }
        }
        return true;
    };
    const auto IsPanelClear = [&](const FVector2D& Position)
    {
        return IsAreaClear(Position, Position + PanelSize);
    };

    const auto IsSweepClear = [&](const FVector2D& Start, const FVector2D& Finish)
    {
        const FVector2D SweepMin(FMath::Min(Start.X, Finish.X), FMath::Min(Start.Y, Finish.Y));
        const FVector2D SweepMax(FMath::Max(Start.X, Finish.X) + PanelSize.X,
            FMath::Max(Start.Y, Finish.Y) + PanelSize.Y);
        return IsAreaClear(SweepMin, SweepMax);
    };
    const auto PushPanelClear = [&](FVector2D& Position)
    {
        if (IsPanelClear(Position))
        {
            return true;
        }
        // Find the smallest displacement clear of every obstacle, inside the safety area.
        TArray<double, TInlineAllocator<5>> Xs = { Position.X };
        TArray<double, TInlineAllocator<5>> Ys = { Position.Y };
        for (const FBox2D& Obstacle : Obstacles)
        {
            Xs.Add(Obstacle.Min.X - PanelSize.X);
            Xs.Add(Obstacle.Max.X);
            Ys.Add(Obstacle.Min.Y - PanelSize.Y);
            Ys.Add(Obstacle.Max.Y);
        }
        FVector2D Result = Position;
        double BestDistance = TNumericLimits<double>::Max();
        bool bFound = false;
        for (double X : Xs)
        {
            for (double Y : Ys)
            {
                const FVector2D Candidate = ClampPosition(FVector2D(X, Y));
                const double Distance = FVector2D::DistSquared(Position, Candidate);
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

    const double PreferredY = FMath::Clamp(TargetAvoidBounds.Min.Y - PanelSize.Y,
        double(SafeTop), SafeBottom - PanelSize.Y);
    FVector2D Position = bHasInfoPosition ? ClampPosition(InfoPositionRatio * HUDSize)
        : ClampPosition(FVector2D(TargetAvoidBounds.Max.X, PreferredY));
    if (bHasInfoPosition)
    {
        // Horizontal placement is static. Only compensate for excess distance from the monster.
        const double TowardTarget = ScreenBounds.Min.X > Position.X + PanelSize.X
            ? ScreenBounds.Min.X - Position.X - PanelSize.X
            : FMath::Min(ScreenBounds.Max.X - Position.X, 0.0);
        const double Distance = FMath::Abs(TowardTarget);
        const double Limit = FMath::Max(InfoFollowDistance, InfoGap) / Scale;
        if (Distance > Limit)
        {
            const double Excess = FMath::Sign(TowardTarget) * (Distance - Limit);
            const FVector2D Goal = ClampPosition(Position + FVector2D(Excess, 0.0));
            Position = FMath::Vector2DInterpTo(Position, Goal, DeltaTime, InfoFollowSpeed);
            if (FVector2D::Distance(Position, Goal) * Scale <= 0.5f)
            {
                Position = Goal;
            }
        }
    }
    if (!PushPanelClear(Position))
    {
        return;
    }
    if (bHasInfoPosition)
    {
        // Height follows the upper bounds independently of the horizontal distance limit.
        const FVector2D Above(Position.X, PreferredY);
        FVector2D Goal = Position;
        if (IsSweepClear(Position, Above))
        {
            Goal = Above;
        }
        else
        {
            // Move sideways only when needed to rise without crossing either character.
            double BestDistance = TNumericLimits<double>::Max();
            for (const FBox2D& Obstacle : Obstacles)
            {
                const double Sides[] = { Obstacle.Min.X - PanelSize.X, Obstacle.Max.X };
                for (double X : Sides)
                {
                    const FVector2D Side = ClampPosition(FVector2D(X, Position.Y));
                    const FVector2D SideAbove(Side.X, PreferredY);
                    const double Distance = FVector2D::DistSquared(Position, Side);
                    if (IsSweepClear(Position, Side) && IsSweepClear(Side, SideAbove)
                        && Distance < BestDistance)
                    {
                        Goal = Side;
                        BestDistance = Distance;
                    }
                }
            }
        }
        Position = FMath::Vector2DInterpTo(Position, Goal, DeltaTime, InfoFollowSpeed);
        if (FVector2D::Distance(Position, Goal) * Scale <= 0.5f)
        {
            Position = Goal;
        }
    }
    if (!PushPanelClear(Position))
    {
        return;
    }
    bHasInfoPosition = true;
    InfoPositionRatio = Position / HUDSize;

    // The WBP owns panel size and content; C++ only sets its Canvas position.
    CanvasSlot->SetAnchors(FAnchors(0.0f));
    CanvasSlot->SetAlignment(FVector2D::ZeroVector);
    CanvasSlot->SetAutoSize(true);
    CanvasSlot->SetPosition(Position);
    if (MarkerPhase >= ETerTargetMarkerPhase::Hold)
    {
        InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
}

int32 UTerTargetInfoWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
    const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
    const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    const int32 LastLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect,
        OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
    if (!ScreenBounds.bIsValid || MarkerPhase == ETerTargetMarkerPhase::None || !MarkerMID)
    {
        return LastLayer;
    }
    const float Scale = FMath::Max(AllottedGeometry.Scale, UE_SMALL_NUMBER);
    const FVector2D MarkerPadding((FMath::Max(1.0f, MarkerThickness) + 2.0f) / Scale);
    FSlateDrawElement::MakeBox(OutDrawElements, LastLayer + 1,
        AllottedGeometry.ToPaintGeometry(ScreenBounds.GetSize() + MarkerPadding * 2.0,
            FSlateLayoutTransform(ScreenBounds.Min - MarkerPadding)),
        &MarkerBrush, ESlateDrawEffect::None, InWidgetStyle.GetColorAndOpacityTint());
    if (InfoPanel && InfoPanel->IsVisible() && MarkerPhase >= ETerTargetMarkerPhase::Hold
        && LeaderAlpha > UE_SMALL_NUMBER && LeaderMID && LeaderBounds.bIsValid)
    {
        FLinearColor Tint = InWidgetStyle.GetColorAndOpacityTint();
        Tint.A *= LeaderAlpha * MarkerColor.A;
        FSlateDrawElement::MakeBox(OutDrawElements, LastLayer + 1,
            AllottedGeometry.ToPaintGeometry(LeaderBounds.GetSize(),
                FSlateLayoutTransform(LeaderBounds.Min)),
            &LeaderBrush, ESlateDrawEffect::None, Tint);
    }
    return LastLayer + 1;
}

void UTerTargetInfoWidget::HandleInfoChanged()
{
    UTerTargetInfoComponent* Target = GetLockOnTarget();
    if (TargetName)
    {
        TargetName->SetText(Target ? Target->DisplayName : FText::GetEmpty());
    }
    if (TargetHealth)
    {
        const float Percent = Target
            ? Target->Health / FMath::Max(1.0f, Target->MaxHealth) : 0.0f;
        TargetHealth->SetPercent(FMath::Clamp(Percent, 0.0f, 1.0f));
    }
    if (TargetHealthText)
    {
        const FText Health = Target
            ? FText::Format(NSLOCTEXT("TerTargetInfo", "Health", "{0} / {1}"),
                FText::AsNumber(Target->Health), FText::AsNumber(Target->MaxHealth))
            : FText::GetEmpty();
        TargetHealthText->SetText(Health);
    }
    if (InfoPanel)
    {
        InfoPanel->SetVisibility(ESlateVisibility::Hidden);
    }
    OnTargetInfoChanged(Target);
}
