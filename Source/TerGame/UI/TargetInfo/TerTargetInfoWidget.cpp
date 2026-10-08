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

// ---------------- Widget 생명주기 ----------------

UTerTargetInfoWidget::UTerTargetInfoWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> DefaultLeaderMaterial(
        TEXT("/Game/Ter/UI/Hud/TargetInfo/M_TargetInfoLeader.M_TargetInfoLeader"));
    LeaderMaterial = DefaultLeaderMaterial.Object;
}

void UTerTargetInfoWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (!InfoPanel && WidgetTree)
    {
        // The borderless layout uses its existing information container as the moving panel.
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
            Widget->UpdateToggleAnimation(InDeltaTime);
        }
        if (!bTargetInfoEnabled)
        {
            return;
        }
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
    if (!ScreenBounds.bIsValid || MarkerPhase == ETerTargetMarkerPhase::None)
    {
        return LastLayer;
    }
    const float Scale = FMath::Max(AllottedGeometry.Scale, UE_SMALL_NUMBER);
    const FVector2D MarkerPadding((GetLineThickness() + 2.0f) / Scale);
    if (MarkerMID)
    {
        FSlateDrawElement::MakeBox(OutDrawElements, LastLayer + 1,
            AllottedGeometry.ToPaintGeometry(ScreenBounds.GetSize() + MarkerPadding * 2.0,
                FSlateLayoutTransform(ScreenBounds.Min - MarkerPadding)),
            &MarkerBrush, ESlateDrawEffect::None, InWidgetStyle.GetColorAndOpacityTint());
    }
    if (InfoPanel && InfoPanel->IsVisible() && InfoLineProgress > 0.0f)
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
    if (InfoPanel && InfoPanel->IsVisible() && MarkerPhase >= ETerTargetMarkerPhase::Hold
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

// ---------------- Target 제어 / 정보 갱신 ----------------

void UTerTargetInfoWidget::SetLockOnTarget(UTerTargetInfoComponent* NewTarget)
{
    ClearArmorWidgets();
    if (!IsValid(NewTarget))
    {
        NewTarget = nullptr;
    }
    if (UTerTargetInfoComponent* PreviousTarget = GetLockOnTarget())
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
    bArmorIntroEnabled = !bHasPlayedIntro;
    ScreenBounds.Init();
    TargetWorldBounds.Init();
    bHasInfoPosition = false;
    MonsterAvoidanceElapsed = 0.0f;
    PlayerAvoidanceElapsed = 0.0f;
    bAvoidanceMoving = false;
    ResetMarkerAnimation();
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
        SetInfoText(TargetHealthText, Health, 0);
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
    // Replacing armor data rebuilds indexed widgets without resetting the whole target.
    ClearArmorWidgets();
    HandleInfoChanged();
}

// ---------------- Widget 설정 / 추가 회피 등록 ----------------

void UTerTargetInfoWidget::SetTargetInfoEnabled(bool bEnabled)
{
    const bool bChanged = bEnabled != bTargetInfoEnabled;
    if (bEnabled && !bTargetInfoEnabled)
    {
        // Reopening shows a dot and restarts only the leader's reveal, never the completed intro.
        ResetMarkerAnimation();
        if (bHasPlayedIntro)
        {
            bArmorIntroEnabled = false;
        }
    }
    bTargetInfoEnabled = bEnabled;
    if (bChanged)
    {
        const UTerTargetInfoWidget* Parent = ParentHUD.Get();
        ToggleDelay = Parent
            ? FMath::FRandRange(0.0f, FMath::Max(0.0f, Parent->ToggleBlinkTimingVariation)) : 0.0f;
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
        if (bEnabled)
        {
            ArmorWidget->bHasPlayedIntro = bHasPlayedIntro;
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
    if (UTerTargetInfoWidget* Parent = ParentHUD.Get())
    {
        Parent->SetInfoMaterials(TargetMarker, TargetLeader, ArmorMarker, ArmorLeader);
        return;
    }
    MarkerMaterial = TargetMarker;
    LeaderMaterial = TargetLeader;
    ArmorMarkerMaterial = ArmorMarker;
    ArmorLeaderMaterial = ArmorLeader;
    RefreshMaterials();
    for (UTerTargetInfoWidget* Widget : ArmorWidgets)
    {
        Widget->MarkerMaterial = ArmorMarkerMaterial ? ArmorMarkerMaterial : MarkerMaterial;
        Widget->LeaderMaterial = ArmorLeaderMaterial ? ArmorLeaderMaterial : LeaderMaterial;
        Widget->RefreshMaterials();
    }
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
    ExtraActorAvoidanceBounds.Reset();
}

// ---------------- 프레임 갱신 / Armor 자식 관리 ----------------

void UTerTargetInfoWidget::UpdateDisplay(const FGeometry& Geometry, float DeltaTime)
{
    UpdateScreenBounds(Geometry);
    UpdateMarker(Geometry, DeltaTime);
    UpdateMarkerInfo();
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
    // Shuffle once for reveal timing; layout priority is sorted separately every frame.
    for (int32 Index = ArmorIndices.Num() - 1; Index > 0; --Index)
    {
        ArmorIndices.Swap(Index, FMath::RandRange(0, Index));
    }
    for (int32 Index = 0; Index < ArmorIndices.Num(); ++Index)
    {
        UClass* PanelClass = ArmorWidgetClass
            ? ArmorWidgetClass.Get() : UTerArmorInfoWidget::StaticClass();
        UTerTargetInfoWidget* Widget = CreateWidget<UTerTargetInfoWidget>(
            GetOwningPlayer(), PanelClass);
        if (!Widget)
        {
            continue;
        }
        Widget->ParentHUD = this;
        Widget->ArmorIndex = ArmorIndices[Index];
        Widget->bHasPlayedIntro = !bArmorIntroEnabled;
        Widget->ArmorStartDelay = Index * FMath::Max(0.0f, ArmorRevealInterval);
        Widget->MarkerMaterial = ArmorMarkerMaterial ? ArmorMarkerMaterial : MarkerMaterial;
        Widget->LeaderMaterial = ArmorLeaderMaterial ? ArmorLeaderMaterial : LeaderMaterial;
        Widget->MarkerColor = MarkerColor;
        Widget->MarkerThickness = MarkerThickness;
        Widget->MarkerStageDuration = MarkerStageDuration;
        Widget->MarkerHoldDuration = MarkerHoldDuration;
        Widget->MarkerShrinkDuration = MarkerShrinkDuration;
        Widget->MarkerTransitionCurve = MarkerTransitionCurve;
        Widget->MarkerShrinkCurve = MarkerShrinkCurve;
        Widget->LeaderBlinkDuration = LeaderBlinkDuration;
        Widget->LeaderConnectionInterpSpeed = LeaderConnectionInterpSpeed;
        Widget->InfoLineDuration = InfoLineDuration;
        Widget->InfoBoxDuration = InfoBoxDuration;
        Widget->InfoBlinkDuration = InfoBlinkDuration;
        Widget->TextRevealDuration = TextRevealDuration;
        Widget->TextRowStartInterval = TextRowStartInterval;
        Widget->TextShuffleInterval = TextShuffleInterval;
        Widget->TextScrambleCharacters = TextScrambleCharacters;
        Widget->InfoGap = InfoGap;
        Widget->InfoFollowDistance = InfoFollowDistance;
        Widget->InfoFollowSpeed = InfoFollowSpeed;
        Widget->TopExcludedRatio = TopExcludedRatio;
        Widget->BottomExcludedRatio = BottomExcludedRatio;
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
        if (!ArmorWidgets[Index]->GetLockOnTarget()
            || !Target->ArmorBindings.IsValidIndex(ArmorWidgets[Index]->ArmorIndex))
        {
            ArmorWidgets[Index]->ClearLockOnTarget();
            ArmorWidgets[Index]->RemoveFromParent();
            ArmorWidgets.RemoveAt(Index);
        }
    }
    if (MarkerPhase < ETerTargetMarkerPhase::Hold || !ScreenBounds.bIsValid)
    {
        for (UTerTargetInfoWidget* Widget : ArmorWidgets)
        {
            Widget->SetTargetInfoEnabled(false);
        }
        return;
    }
    ArmorRevealElapsed += FMath::Max(0.0f, DeltaTime);
    TArray<UTerTargetInfoWidget*> Ordered;
    for (UTerTargetInfoWidget* Widget : ArmorWidgets)
    {
        Widget->InfoGap = InfoGap;
        Widget->ImmediateAvoidanceRatio = ImmediateAvoidanceRatio;
        Widget->DelayedAvoidanceRatio = DelayedAvoidanceRatio;
        Widget->AvoidanceDelay = AvoidanceDelay;
        Widget->PlayerBoundsGap = PlayerBoundsGap;
        Widget->WidgetGap = WidgetGap;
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
        // Information panels reserve a vertical band even when placed on opposite sides.
        Panels.Add(FBox2D(FVector2D(0.0, Min.Y),
            FVector2D(Geometry.GetLocalSize().X, Min.Y + InfoPanel->GetDesiredSize().Y)));
    }
    for (UTerTargetInfoWidget* Widget : Ordered)
    {
        if (bArmorIntroEnabled && MarkerPhase < ETerTargetMarkerPhase::Shrink
            && ArmorRevealElapsed < Widget->ArmorStartDelay)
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
        Widget->ClearLockOnTarget();
        Widget->RemoveFromParent();
    }
    ArmorWidgets.Reset();
    bArmorWidgetsCreated = false;
    ArmorRevealElapsed = 0.0f;
}

// ---------------- 바운드 투영 / 회피 대상 수집 ----------------

FBox2D UTerTargetInfoWidget::ProjectWorldBounds(const FBox& Bounds,
    const FGeometry& Geometry, bool bAllowPartial) const
{
    APlayerController* Player = GetOwningPlayer();
    const FGeometry PlayerGeometry = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(Player);
    const float Scale = UWidgetLayoutLibrary::GetViewportScale(this);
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
    if (!Target || !Player || Geometry.GetLocalSize().IsNearlyZero())
    {
        return;
    }

    FVector WorldMin;
    FVector WorldMax;
    const bool bValidBounds = ArmorIndex == INDEX_NONE
        ? Target->GetWorldBounds(WorldMin, WorldMax)
        : Target->GetArmorWorldBounds(ArmorIndex, WorldMin, WorldMax);
    if (!bValidBounds)
    {
        return;
    }
    const FBox WorldBounds(WorldMin, WorldMax);
    TargetWorldBounds = WorldBounds;

    ScreenBounds = ProjectWorldBounds(WorldBounds, Geometry, false);

    if (UTerTargetInfoWidget* Parent = ParentHUD.Get())
    {
        // Keep the complete armor marker brush, including its padding, inside the target marker.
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

// ---------------- 패널 배치 / 지연 회피 / 경유점 ----------------

void UTerTargetInfoWidget::UpdateInfoPlacement(const FGeometry& Geometry, float DeltaTime)
{
    bInfoFallback = false;
    if (!InfoPanel)
    {
        return;
    }
    InfoPanel->SetVisibility(ESlateVisibility::Hidden);
    if (!GetLockOnTarget())
    {
        return;
    }
    if (!ScreenBounds.bIsValid)
    {
        UpdateFallbackInfoPlacement(Geometry, DeltaTime);
        return;
    }

    const FVector2D HUDSize = Geometry.GetLocalSize();
    const FVector2D PanelSize = InfoPanel->GetDesiredSize();
    if (PanelSize.IsNearlyZero())
    {
        return;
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
        // Whole-target information must remain above every armor panel.
        SafeTop = FMath::Max(double(SafeTop),
            (Parent->InfoPositionRatio * HUDSize).Y + Parent->InfoPanel->GetDesiredSize().Y
                + PanelGap);
    }
    if (Parent && PanelSize.Y > SafeBottom - SafeTop)
    {
        return;
    }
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
    // Only existing panels and explicit extra registrations remain unconditional obstacles.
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
            // Prefer above upper parts and below lower parts before reversing the bend.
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
        // Prefer upper corners, then search the normal display area before using the fixed HUD.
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
        if (PanelSize.Y > SafeBottom - SafeTop)
        {
            return false;
        }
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
        // Horizontal placement is static. Only compensate for excess distance from the monster.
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
        // First appearance initializes a position; every subsequent move is interpolated.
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
    // Each entity needs continuous contact; alternating contacts do not share a timer.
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
        // Once avoidance begins, continue through the outer region without waiting again.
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
        // Try clear corner waypoints rather than teleporting across an avoidance region.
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
            // Safety bands constrain destinations; detours may use the full viewport.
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
    if (ParentHUD.IsValid() || !GetLockOnTarget() || !InfoPanel || !bTargetInfoEnabled)
    {
        return;
    }
    const FVector2D Size = Geometry.GetLocalSize();
    if (Size.IsNearlyZero())
    {
        return;
    }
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
    // Persistent lock-on information overrides safety bands and avoidance only in this fallback.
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
        // Overlay supplies desired size at the HUD origin; translation applies the same position.
        OverlaySlot->SetHorizontalAlignment(HAlign_Left);
        OverlaySlot->SetVerticalAlignment(VAlign_Top);
        OverlaySlot->SetPadding(FMargin(0.0f));
        InfoPanel->SetRenderTranslation(Position);
    }
}

// ---------------- 머티리얼 / 표시 애니메이션 ----------------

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
    if (!bToggleAnimating)
    {
        return;
    }
    ToggleElapsed += FMath::Max(0.0f, DeltaTime);
    if (ToggleElapsed < ToggleDelay)
    {
        return;
    }
    if (bTargetInfoEnabled)
    {
        // Showing uses the existing leader blink after this small per-armor delay.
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
        // The root must keep ticking until delayed armor transitions have also finished.
        if (!ParentHUD.IsValid() && ArmorWidgets.ContainsByPredicate(
            [](const UTerTargetInfoWidget* Widget) { return Widget->bToggleAnimating; }))
        {
            return;
        }
        SetVisibility(ESlateVisibility::Hidden);
        bToggleAnimating = false;
    }
}

void UTerTargetInfoWidget::ResetMarkerAnimation()
{
    ResetTextReveal();
    MarkerPhase = !GetLockOnTarget() ? ETerTargetMarkerPhase::None
        : bHasPlayedIntro ? ETerTargetMarkerPhase::Settled : ETerTargetMarkerPhase::Dot;
    MarkerElapsed = 0.0f;
    MarkerExpansion = 0.0f;
    bLeaderVisible = false;
    LeaderElapsed = 0.0f;
    LeaderStartAlpha = 0.0f;
    LeaderAlpha = 0.0f;
    LeaderBounds.Init();
    InfoRevealPhase = bHasPlayedIntro ? EInfoRevealPhase::Complete : EInfoRevealPhase::Waiting;
    bLeaderConnectionInitialized = false;
    bLeaderAngleInitialized = false;
    InfoRevealElapsed = 0.0f;
    InfoLineProgress = 0.0f;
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
    const UTerTargetInfoWidget* Parent = ParentHUD.Get();
    if (Parent && Parent->MarkerPhase >= ETerTargetMarkerPhase::Shrink)
    {
        // Armor shares the whole marker's shrink clock, including delayed armor intros.
        MarkerPhase = Parent->MarkerPhase;
        MarkerElapsed = Parent->MarkerElapsed;
    }
    else if (Parent && MarkerPhase >= ETerTargetMarkerPhase::Shrink)
    {
        MarkerPhase = ETerTargetMarkerPhase::Hold;
        MarkerElapsed = 0.0f;
    }
    const UTerTargetInfoWidget* ShrinkOwner = Parent ? Parent : this;
    const float Duration = MarkerPhase == ETerTargetMarkerPhase::Shrink
        ? ShrinkOwner->MarkerShrinkDuration : MarkerStageDuration;
    float Progress = Duration > 0.0f ? FMath::Clamp(MarkerElapsed / Duration, 0.0f, 1.0f)
        : 1.0f;
    const UCurveFloat* Curve = MarkerPhase == ETerTargetMarkerPhase::Shrink
        ? ShrinkOwner->MarkerShrinkCurve.Get() : MarkerTransitionCurve.Get();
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
        MarkerMID->SetScalarParameterValue(TEXT("Thickness"), GetLineThickness());
        MarkerMID->SetScalarParameterValue(TEXT("Expansion"), MarkerExpansion);
        MarkerMID->SetScalarParameterValue(TEXT("Shape"), Shape);
        MarkerMID->SetScalarParameterValue(TEXT("Corner"), Corner);
    }
}

void UTerTargetInfoWidget::UpdateInfoReveal(float DeltaTime)
{
    if (!InfoPanel)
    {
        return;
    }
    if (bInfoFallback)
    {
        // Persistent fallback information must never wait for a missing leader.
        InfoRevealPhase = EInfoRevealPhase::Complete;
    }
    if (InfoRevealPhase == EInfoRevealPhase::Waiting
        && MarkerPhase >= ETerTargetMarkerPhase::Hold && InfoPanel->IsVisible())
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

// ---------------- 적 정보 행 / 시간차 문자 복원 ----------------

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

void UTerTargetInfoWidget::UpdateMarkerInfo()
{
    if (!MarkerInfoPanel) return;
    const bool bVisible = bTargetInfoEnabled && ScreenBounds.bIsValid
        && MarkerPhase >= ETerTargetMarkerPhase::RoundedSquare
        && MarkerPhase < ETerTargetMarkerPhase::Settled;
    MarkerInfoPanel->SetVisibility(bVisible
        ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    if (!bVisible) return;
    // 리드라인 회피 배치와 분리하여 네모 오른쪽 위에 고정하고, 네모 축소 중 함께 숨긴다.
    MarkerInfoPanel->SetRenderTranslation(FVector2D(
        ScreenBounds.Max.X + MarkerInfoGap, ScreenBounds.Min.Y));
    const float Fade = MarkerPhase == ETerTargetMarkerPhase::Shrink
        ? 1.0f - FMath::Clamp(MarkerElapsed / FMath::Max(UE_SMALL_NUMBER,
            MarkerShrinkDuration), 0.0f, 1.0f) : 1.0f;
    MarkerInfoPanel->SetRenderOpacity(Fade);
    // 현재 프레임의 스캔 정보 영역을 예약하여 전체/장갑 정보 패널이 함께 피하게 한다.
    const FVector2D Size = MarkerInfoPanel->GetDesiredSize();
    if (Size.X <= 0.0 || Size.Y <= 0.0) return;
    const FVector2D Min = MarkerInfoPanel->GetRenderTransform().Translation;
    ExtraAvoidanceBounds.Add(FBox2D(Min, Min + Size));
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
        if (Existing.Widget == Text) Line = &Existing;
    }
    if (!Line)
    {
        Line = &TextLines.AddDefaulted_GetRef();
        Line->Widget = Text;
        Line->Row = Row;
        Line->bMarkerText = bMarkerText;
        Line->RevealSeed = FMath::Rand();
        Text->SetRenderOpacity(0.0f);
    }
    if (Line->FinalText.EqualTo(FinalText)) return;
    Line->FinalText = FinalText;
    const float End = Row * FMath::Max(0.0f, TextRowStartInterval)
        + FMath::Max(0.0f, TextRevealDuration);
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
        const float Age = Elapsed - Line.Row * FMath::Max(0.0f, TextRowStartInterval);
        Line.Widget->SetRenderOpacity(Age >= 0.0f ? 1.0f : 0.0f);
        if (Age < 0.0f) continue;
        const float Duration = FMath::Max(0.0f, TextRevealDuration);
        if (Duration <= 0.0f || Age >= Duration) Line.Widget->SetText(Line.FinalText);
        else if (Step != LastStep)
        {
            Line.Widget->SetText(FText::FromString(MakeScrambledText(
                Line.FinalText.ToString(), Age / Duration, TextScrambleCharacters, Line.RevealSeed)));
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
    // The same two-pulse waveform drives leader, panel content, and Tab hiding.
    return 0.5f + 0.5f * FMath::Cos(Progress * 4.0f * UE_PI);
}

// ---------------- 리드라인 방향 / 연결점 / 연출 ----------------

ETerInfoLinePlacement UTerTargetInfoWidget::GetInfoLinePlacement() const
{
    if (const UTerTargetInfoWidget* Parent = ParentHUD.Get())
    {
        return Parent->ArmorWidgetLinePlacement;
    }
    return InfoKind == ETerTargetInfoKind::Armor
        ? ArmorWidgetLinePlacement : TargetWidgetLinePlacement;
}

FVector2D UTerTargetInfoWidget::GetArmorLeaderDirection() const
{
    const UTerTargetInfoWidget* Parent = ParentHUD.Get();
    const FVector2D Direction = Parent && Parent->ScreenBounds.bIsValid
        ? ScreenBounds.GetCenter() - Parent->ScreenBounds.GetCenter() : FVector2D::ZeroVector;
    // Coincident centers have no direction; use the existing diagonal in that case.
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
    // Slide the connection between edges; the entire horizontal segment shares this height.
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
    // Steepen the diagonal instead of overshooting and folding back into the panel.
    const double MaximumRun = FMath::Max(0.0, Width - HorizontalRun);
    double DiagonalRun = FMath::Min(FMath::Abs(Connection.Y - Start.Y), MaximumRun);
    const UTerTargetInfoWidget* Parent = ParentHUD.Get();
    if (Parent && Parent->InfoPanel
        && Parent->ArmorLeaderAngleMode == ETerLeaderAngleMode::InfoToMarkerDirection)
    {
        const FVector2D ReferenceDirection = GetArmorLeaderDirection();
        if (!ReferenceDirection.IsNearlyZero())
        {
            // Absolute slope mirrors across the marker's horizontal line on either panel side.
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
    // Extend the horizontal segment across the panel without changing its diagonal approach.
    End = FVector2D(FMath::Lerp(PanelMax.X, PanelMin.X, LeaderConnectionRatio), Connection.Y);
}

void UTerTargetInfoWidget::UpdateLeader(const FGeometry& Geometry, float DeltaTime)
{
    LeaderBounds.Init();
    if (bInfoFallback || !ScreenBounds.bIsValid || !InfoPanel || !InfoPanel->IsVisible()
        || MarkerPhase < ETerTargetMarkerPhase::Hold)
    {
        bLeaderVisible = false;
        LeaderAlpha = 0.0f;
        return;
    }
    if (bToggleAnimating && bTargetInfoEnabled && ToggleElapsed < ToggleDelay)
    {
        return;
    }
    FVector2D Start;
    FVector2D Elbow;
    FVector2D End;
    FVector2D Connection;
    GetLeaderPoints(Geometry, DeltaTime, Start, Elbow, End, Connection);
    const double PanelCenterX = (InfoPositionRatio * Geometry.GetLocalSize()).X
        + InfoPanel->GetDesiredSize().X * 0.5;
    const double LeaderSide = PanelCenterX >= ScreenBounds.GetCenter().X ? 1.0 : -1.0;
    // Mirror the angle test on the current panel side. Vertical (90 degrees) stays visible.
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
        // Materials own their colors; update only geometry and animation parameters.
        LeaderMID->SetScalarParameterValue(TEXT("Thickness"), Thickness);
        SetPoint(TEXT("StartPoint"), Start);
        SetPoint(TEXT("BendPoint"), Elbow);
        SetPoint(TEXT("EndPoint"), End);
    }
}
