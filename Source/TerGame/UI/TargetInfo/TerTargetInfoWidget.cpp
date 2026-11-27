#include "UI/TargetInfo/TerTargetInfoWidget.h"
#include "Player/Component/TerLockOnComponent.h"

#include "UI/Viewmodel/TerArmorInfoViewModel.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "UI/TargetInfo/TerArmorInfoWidget.h"
#include "UI/TargetInfo/TerTargetCornerScanWidget.h"
#include "UI/TargetInfo/TerTargetInfoProfile.h"
#include "UI/TargetInfo/TerTargetInfoProfileComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "UI/TargetInfo/TerTargetInfoMessages.h"
#include "UI/TargetInfo/TerTargetInfoTags.h"
#include "UI/TargetInfo/TerTargetInfoProvider.h"
#include "Combat/TerCombatGameplayTags.h"
#include "UI/Foundation/TerHUDSurfaceWidget.h"
#include "UI/Foundation/TerHUDAnimationLibrary.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "Engine/GameInstance.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/MeshComponent.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Curves/CurveFloat.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Framework/Text/SlateTextRun.h"
#include "UObject/UnrealType.h"
#include "EnhancedInputComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElementTypes.h"
#include "Styling/CoreStyle.h"
#include "UI/Style/TerUIStyleSettings.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"

// --- Widget 생명주기 ---------------------------------------------------------------------------------

UTerTargetInfoWidget::UTerTargetInfoWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    bUseWorldTime = true;
    HealthPlacementByRank.Add(TerCombatGameplayTags::Character_Type_Enemy_Boss,
        ETerTargetHealthPlacement::ScreenTopCenter);
    HealthPlacementByRank.Add(TerCombatGameplayTags::Character_Type_Enemy_Elite,
        ETerTargetHealthPlacement::AboveTarget);
    HealthPlacementByRank.Add(TerCombatGameplayTags::Character_Type_Enemy_Normal,
        ETerTargetHealthPlacement::AboveTarget);

}

bool UTerTargetInfoWidget::AddHUDToPlayerScreen(int32 ZOrder)
{
    // 레이어 등록만 수행하고 배치와 슬롯 설정은 루트 BP에 맡긴다. 장갑도 동일한 레이어를 사용한다.
    UUserWidget* Root = HUDRoot ? HUDRoot.Get() : this;
    Root->SetVisibility(ESlateVisibility::HitTestInvisible);
    UGameInstance* Instance = GetGameInstance();
    UTerUIManagerSubsystem* Manager = Instance ? Instance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
    return Manager && Manager->RegisterLayerWidget(GetOwningLocalPlayer(),
        ParentHUD.IsValid() ? ParentHUD->HUDLayerTag : HUDLayerTag, Root);
}

void UTerTargetInfoWidget::RemoveFromParent()
{
    if (UGameInstance* Instance = GetGameInstance())
    {
        if (UTerUIManagerSubsystem* Manager = Instance->GetSubsystem<UTerUIManagerSubsystem>())
        {
            Manager->UnregisterLayerWidget(HUDRoot ? HUDRoot.Get() : this);
        }
    }
    if (HUDRoot)
    {
        UUserWidget* Root = HUDRoot;
        HUDRoot = nullptr;
        Root->RemoveFromParent();
    }
    Super::RemoveFromParent();
}

void UTerTargetInfoWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    if (BackgroundMaterial) SetBackgroundMaterial(BackgroundMaterial);
}

void UTerTargetInfoWidget::SetBackgroundMaterial(UMaterialInterface* Material)
{
    BackgroundMaterial = Material;
    if (CornerScanMarker) CornerScanMarker->SetBackgroundMaterial(Material);
    if (!BackgroundImage) return;
    // Designer의 이미지 크기·색·슬롯을 보존하고 브러시 리소스만 교체한다.
    FSlateBrush Brush = BackgroundImage->GetBrush();
    Brush.SetResourceObject(Material);
    BackgroundImage->SetBrush(Brush);
}

void UTerTargetInfoWidget::BindBackgroundImage(UImage* Image)
{
    BackgroundImage = Image;
    if (BackgroundMaterial) SetBackgroundMaterial(BackgroundMaterial);
}

void UTerTargetInfoWidget::BindCornerScanMarker(UTerTargetCornerScanWidget* Marker)
{
    CornerScanMarker = Marker;
    if (CornerScanMarker && BackgroundMaterial)
    {
        CornerScanMarker->SetBackgroundMaterial(BackgroundMaterial);
    }
}

float FTerTargetCornerScanSettings::GetCornerArrivalTime() const
{
    return FMath::Max(0.0f, CornerBlinkDuration) + FMath::Max(0.0f, CornerMoveDelay)
        + FMath::Max(0.01f, GrowDuration);
}

void FTerTargetCornerScanSettings::EvaluateCornerTransform(float Elapsed,
    float& OutScale, float& OutRotation) const
{
    const float MoveStart = FMath::Max(0.0f, CornerBlinkDuration) + FMath::Max(0.0f, CornerMoveDelay);
    const float Time = (Elapsed - MoveStart) / FMath::Max(0.01f, GrowDuration);
    OutScale = FMath::Lerp(FMath::Max(0.0f, StartScale), FMath::Max(0.0f, EndScale),
        UTerUIEffectLibrary::EvaluateProgress(GrowthCurve, Time, true));
    OutRotation = FMath::Lerp(StartRotation, EndRotation,
        UTerUIEffectLibrary::EvaluateProgress(RotationCurve, Time, true));
}

void UTerTargetInfoWidget::UpdateCornerScanMarker(const FGeometry& Geometry, float DeltaTime)
{
    if (!CornerScanMarker) return;
    FLinearColor Color = MarkerColor;
    if (MarkerMID) MarkerMID->GetVectorParameterValue(FMaterialParameterInfo(TEXT("MarkerColor")), Color);
    const bool bFocus = ArmorFocusPhase != EArmorFocusPhase::None;
    const UTerArmorInfoWidget* Armor = Cast<UTerArmorInfoWidget>(this);
    const bool bReturningFromFocus = ArmorDockPhase == EArmorDockPhase::Moving && bArmorDockedOnce;
    const UTerTargetInfoViewModel* Target = (bFocus || bReturningFromFocus) && Armor && Armor->ViewModel
        ? GetLockOnTarget() : nullptr;
    const APawn* Pawn = Target ? GetOwningPlayerPawn() : nullptr;
    const UTerLockOnComponent* LockOn = Pawn ? Pawn->FindComponentByClass<UTerLockOnComponent>() : nullptr;
    const bool bShowCompletedCorner = LockOn && LockOn->GetLockOnTarget() == Target->GetTargetActor()
        && LockOn->IsArmorFocusHighlightActive(Armor->ViewModel->EntryId);
    if (bShowCompletedCorner)
    {
        const float Remaining = LockOn->GetHighlightRemainingTime();
        const float Age = LockOn->GetHighlightElapsedTime();
        const float ExitDuration = GetScanSequence()
            ? FMath::Max(0.05f, ArmorDockMoveDuration) : ArmorDockMoveDuration;
        if (ExitDuration > 0.0f && Remaining < ExitDuration)
        {
            Color.A *= UTerUIEffectLibrary::GetToggleBlink(1.0f - Remaining / ExitDuration, 2);
        }
        else if (ArmorFocusBlinkDuration > 0.0f && Age < ArmorFocusBlinkDuration)
        {
            Color.A *= UTerUIEffectLibrary::GetToggleBlink(Age / ArmorFocusBlinkDuration, 3);
        }
    }
    const bool bUseCompletedCorner = bShowCompletedCorner || bFocus;
    const float Elapsed = bUseCompletedCorner ? GetScanInnerEndTime() : ScanElapsed;
    float CornerReveal = 1.0f;
    float DotReveal = -1.0f;
    FTerTargetCornerScanSettings Settings = CornerScan;
    float CornerPixels = -1.0f;
    float DotOpacity = 0.0f;
    if (const FTerTargetInfoScanSequence* Sequence = GetScanSequence())
    {
        CornerPixels = FMath::Max(0.0f, Sequence->CornerLengthPixels);
        CornerReveal = bUseCompletedCorner ? 1.0f : EvaluateScanProgress(Sequence->CornerCurve.Get(),
            Sequence->CornerDuration > 0.0f ? Elapsed / Sequence->CornerDuration : 1.0f, true);
        if (!bUseCompletedCorner && ScanExitAt >= 0.0f)
        {
            CornerReveal *= 1.0f - EvaluateScanProgress(Sequence->ExitCurve.Get(),
                Sequence->ExitDuration > 0.0f ? (Elapsed - ScanExitAt) / Sequence->ExitDuration : 1.0f);
        }
        Settings.InnerStartRatio = Sequence->DotStartRatio;
        Settings.InnerEndRatio = Sequence->DotEndRatio;
        const float DotAge = Elapsed - Sequence->DotDelay;
        const float MoveAge = DotAge - Sequence->DotBlinkDuration;
        const float ExitAge = MoveAge - Sequence->DotMoveDuration;
        DotReveal = MoveAge < 0.0f ? 0.0f : EvaluateScanProgress(Sequence->DotMoveCurve.Get(),
            Sequence->DotMoveDuration > 0.0f ? MoveAge / Sequence->DotMoveDuration : 1.0f, true);
        if (!bUseCompletedCorner && DotAge >= 0.0f)
        {
            // 등장 3번 깜빡임 → 이동 중 표시 → 이동이 끝나면 3번 깜빡이며 사라진다(마지막은 꺼진 상태).
            if (MoveAge < 0.0f)
            {
                DotOpacity = UTerUIEffectLibrary::GetToggleBlink(DotAge / Sequence->DotBlinkDuration, 3);
            }
            else if (ExitAge < 0.0f)
            {
                DotOpacity = 1.0f;
            }
            else
            {
                DotOpacity = ExitAge < Sequence->DotExitBlinkDuration
                    ? UTerUIEffectLibrary::GetToggleBlink(ExitAge / Sequence->DotExitBlinkDuration, 3)
                    : Sequence->DotFadeOutDuration > 0.0f
                        ? 1.0f - EvaluateScanProgress(Sequence->DotFadeOutCurve.Get(),
                            (ExitAge - Sequence->DotExitBlinkDuration) / Sequence->DotFadeOutDuration)
                        : 0.0f;
            }
        }
    }
    if (bUseCompletedCorner) DotReveal = 0.0f;
    const bool bShowScan = !bFocus && ArmorDockPhase == EArmorDockPhase::Leader
        && MarkerPhase != ETerTargetMarkerPhase::None && MarkerPhase != ETerTargetMarkerPhase::Settled;
    CornerScanMarker->SetScanSequenceFrame(CornerPixels, DotOpacity);
    CornerScanMarker->SetMarkerState(Geometry, ScreenBounds, Settings, Elapsed,
        bUseCompletedCorner ? Elapsed + 1.0f : GetScanEraseStartTime(),
        bUseCompletedCorner ? 1.0f : MarkerExpansion, GetLineThickness(), Color,
        bTargetInfoEnabled && ScreenBounds.bIsValid && (bShowCompletedCorner || bShowScan), BackgroundPadding,
        Armor ? Armor->CornerLinePadding : FMargin(0.0f),
        Armor ? Armor->CornerLineInsetRatio : FMargin(0.0f), DeltaTime, CornerReveal, DotReveal);
}

void UTerTargetInfoWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (!LeaderMaterial)
    {
        LeaderMaterial = UTerUIStyleSettings::Get().DefaultTargetLeaderMaterial.Get();
    }
    if (!LeaderMaterial && !UTerUIStyleSettings::Get().DefaultTargetLeaderMaterial.IsNull())
    {
        DefaultLeaderLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
            UTerUIStyleSettings::Get().DefaultTargetLeaderMaterial.ToSoftObjectPath(),
            FStreamableDelegate::CreateUObject(this, &ThisClass::HandleDefaultLeaderLoaded));
    }
    if (!InfoPanel && WidgetTree)
    {
        // Designer의 InfoContent를 이동할 정보 패널로 사용한다.
        InfoPanel = WidgetTree->FindWidget(TEXT("InfoContent"));
    }
    BindTargetInfoRows();
    if (InfoKind == ETerTargetInfoKind::WholeTarget && !TargetHealthPanel)
    {
        if (WidgetTree) TargetHealthPanel = WidgetTree->FindWidget(TEXT("WBP_TargetHPInfoWidget"));
        if (!TargetHealthPanel) TargetHealthPanel = TargetHealth;
    }
    if (TargetHealthPanel) TargetHealthPanel->SetRenderOpacity(0.0f);
    RefreshMaterials();
    APlayerController* Player = GetOwningPlayer();
    RefreshToggleInput();
    SetTargetInfoEnabled(bTargetInfoEnabled);
    if (!ParentHUD.IsValid() && Player && Player->IsLocalController()
        && UGameplayMessageSubsystem::HasInstance(this))
    {
        TargetChangedListener.Unregister();
        TargetChangedListener = UGameplayMessageSubsystem::Get(this)
            .RegisterListener<FTerLockOnTargetChangedMessage>(
                TerTargetInfoTags::Message_LockOn_TargetChanged,
                this, &ThisClass::HandleLockOnTargetChangedMessage);
        BossEncounterListener.Unregister();
        BossEncounterListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
            TerTargetInfoTags::Message_BossEncounter_Started, this, &ThisClass::HandleBossEncounter);
        FTerBossEncounterRequest Request;
        Request.PlayerController = Player;
        UGameplayMessageSubsystem::Get(this).BroadcastMessage(
            TerTargetInfoTags::Message_BossEncounter_Request, Request);
    }
    if (UTerTargetInfoViewModel* Target = GetLockOnTarget())
    {
        Target->OnInfoChanged.AddUniqueDynamic(this, &ThisClass::HandleInfoChanged);
        if (!ParentHUD.IsValid())
        {
            Target->OnArmorListChanged.AddUniqueDynamic(this, &ThisClass::HandleArmorListChanged);
        }
    }
    HandleInfoChanged();
    if (!ParentHUD.IsValid() && Player && Player->IsLocalController())
    {
        RequestDefaultProfile();
    }
}

void UTerTargetInfoWidget::RefreshToggleInput()
{
    if (APlayerController* PreviousPlayer = ToggleInputPlayer.Get())
    {
        PreviousPlayer->PopInputComponent(ToggleInputComponent);
    }
    ToggleInputComponent = nullptr;
    ToggleInputPlayer.Reset();
    APlayerController* Player = GetOwningPlayer();
    if (!ParentHUD.IsValid() && Player && Player->IsLocalController() && ToggleInputAction)
    {
        ToggleInputComponent = NewObject<UEnhancedInputComponent>(this);
        ToggleInputComponent->BindAction(ToggleInputAction, ETriggerEvent::Started, this, &ThisClass::ToggleTargetInfo);
        Player->PushInputComponent(ToggleInputComponent);
        ToggleInputPlayer = Player;
    }
}

void UTerTargetInfoWidget::RequestDefaultProfile()
{
    const TSoftObjectPtr<UTerTargetInfoProfile>& Profile = GetDefault<UTerTargetInfoProfileSettings>()->DefaultProfile;
    if (!Profile.IsNull())
    {
        DefaultProfileLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Profile.ToSoftObjectPath(),
            FStreamableDelegate::CreateUObject(this, &ThisClass::HandleDefaultProfileLoaded));
    }
}

void UTerTargetInfoWidget::HandleDefaultProfileLoaded()
{
    const UTerTargetInfoProfile* Profile = GetDefault<UTerTargetInfoProfileSettings>()->DefaultProfile.Get();
    if (!Profile)
    {
        return;
    }
    TArray<FSoftObjectPath> Paths;
    Profile->CollectAssetPaths(Paths);
    if (Paths.IsEmpty())
    {
        ApplyDefaultProfile();
        return;
    }
    DefaultProfileAssetsLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths),
        FStreamableDelegate::CreateUObject(this, &ThisClass::ApplyDefaultProfile));
}

void UTerTargetInfoWidget::ApplyDefaultProfile()
{
    const UTerTargetInfoProfile* Profile = GetDefault<UTerTargetInfoProfileSettings>()->DefaultProfile.Get();
    if (!Profile)
    {
        return;
    }
    DefaultProfile = Profile;
    ActiveTargetProfile.Reset();
    RefreshTargetProfile();
    if (GetLockOnTarget() && GetScanSequence())
    {
        if (bReusingCompletedLockOnEntry) PlayTargetChangeAnimation();
        else ResetMarkerAnimation();
    }
    ClearArmorWidgets();
    RefreshBossHealthPanel();
    HandleInfoChanged();
}

void UTerTargetInfoWidget::HandleDefaultLeaderLoaded()
{
    DefaultLeaderLoadHandle.Reset();
    if (!LeaderMaterial)
    {
        LeaderMaterial = UTerUIStyleSettings::Get().DefaultTargetLeaderMaterial.Get();
        if (LeaderMaterial) { RefreshMaterials(); }
    }
}

void UTerTargetInfoWidget::NativeDestruct()
{
    if (DefaultProfileLoad) DefaultProfileLoad->CancelHandle();
    if (DefaultProfileAssetsLoad) DefaultProfileAssetsLoad->CancelHandle();
    DefaultProfileLoad.Reset();
    DefaultProfileAssetsLoad.Reset();
    DefaultProfile.Reset();
    if (DefaultLeaderLoadHandle)
    {
        DefaultLeaderLoadHandle->CancelHandle();
        DefaultLeaderLoadHandle.Reset();
    }
    TextLines.Reset();
    AvoidanceMeshCaches.Reset();
    BoundsCachedPawn.Reset();
    for (auto& Cache : BoundsProjectionCache) Cache.Reset();
    BoundsProjectionFrame = MAX_uint64;
    ClearArmorWidgets();
    if (APlayerController* Player = ToggleInputPlayer.Get())
    {
        Player->PopInputComponent(ToggleInputComponent);
    }
    ToggleInputComponent = nullptr;
    ToggleInputPlayer.Reset();
    TargetChangedListener.Unregister();
    BossEncounterListener.Unregister();
    ClearBossEncounter();
    BossHealthPanel = nullptr;
    if (UTerTargetInfoViewModel* Target = GetLockOnTarget())
    {
        Target->OnInfoChanged.RemoveDynamic(this, &ThisClass::HandleInfoChanged);
        Target->OnArmorListChanged.RemoveDynamic(this, &ThisClass::HandleArmorListChanged);
    }
    Super::NativeDestruct();
}

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarTerTargetInfoDebugArmorLayout(
    TEXT("ter.TargetInfo.DebugArmorLayout"), 0,
    TEXT("Draw the armor panel leader layout (0: off, 1: on). ")
    TEXT("White: placeable screen area / Red: avoided areas (corner scans, HP, docked rows) / ")
    TEXT("Cyan: primary 3D bend direction / Yellow: opposite 3D bend direction / Green: panel goal and bend / ")
    TEXT("Red X: part docked under the health panel because no slot was found"));
#endif

void UTerTargetInfoWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    InDeltaTime = UTerHUDAnimationLibrary::GetHUDDeltaSeconds(this);
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (InDeltaTime <= 0.0f) return;
    if (!ParentHUD.IsValid())
    {
        UpdateToggleAnimation(InDeltaTime);
        for (UTerTargetInfoWidget* Widget : ArmorWidgets)
        {
            if (IsValid(Widget)) Widget->UpdateToggleAnimation(InDeltaTime);
        }
        if (BossHealthPanel && bBossPanelShown != ShouldShowBossHealthPanel())
        {
            RefreshBossHealthPanel();
        }
        if (!bTargetInfoEnabled || !GetLockOnTarget())
        {
            if (BossHealthPanel && bBossPanelShown) UTerUIEffectLibrary::ApplyOpacity(BossHealthPanel, 1.0f);
            if (!bTargetInfoEnabled) return;
        }
        UpdateDisplay(MyGeometry, InDeltaTime);
        UpdateArmorWidgets(MyGeometry, InDeltaTime);
        UpdateArmorSelectionIndicator(MyGeometry, InDeltaTime);
#if !UE_BUILD_SHIPPING
        // 디버그 표시는 위젯 갱신과 무관하게 매 프레임 다시 그려야 하므로 켜져 있는 동안 Paint를 무효화한다.
        const bool bDrawLayoutDebug = CVarTerTargetInfoDebugArmorLayout.GetValueOnGameThread() != 0;
        if (bDrawLayoutDebug || bWasArmorLayoutDebugDrawn)
        {
            if (const TSharedPtr<SWidget> Cached = GetCachedWidget())
            {
                Cached->Invalidate(EInvalidateWidgetReason::Paint);
            }
        }
        bWasArmorLayoutDebugDrawn = bDrawLayoutDebug;
#endif
    }
}

#if !UE_BUILD_SHIPPING

int32 UTerTargetInfoWidget::PaintArmorLayoutDebug(const FGeometry& Geometry,
    FSlateWindowElementList& OutDrawElements, int32 LayerId) const
{
    const float Thickness = 1.5f / FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const int32 Layer = LayerId + 1;
    TArray<FVector2D> Points;
    const auto DrawBox = [&](const FBox2D& Box, const FLinearColor& Color)
    {
        if (!Box.bIsValid) return;
        Points = { Box.Min, FVector2D(Box.Max.X, Box.Min.Y), Box.Max, FVector2D(Box.Min.X, Box.Max.Y), Box.Min };
        UTerUIEffectLibrary::MakeStroke(OutDrawElements, Layer, Geometry, Points, Color, Thickness);
    };
    const auto DrawLine = [&](const FVector2D& A, const FVector2D& B, const FLinearColor& Color)
    {
        Points = { A, B };
        UTerUIEffectLibrary::MakeStroke(OutDrawElements, Layer, Geometry, Points, Color, Thickness);
    };
    const auto DrawMark = [&](const FVector2D& Center, double Radius, const FLinearColor& Color)
    {
        DrawBox(FBox2D(Center - FVector2D(Radius), Center + FVector2D(Radius)), Color);
    };
    const FLinearColor White(1.0f, 1.0f, 1.0f, 0.6f);
    const FLinearColor Red(1.0f, 0.15f, 0.15f, 0.9f);
    const FLinearColor Cyan(0.2f, 0.9f, 1.0f, 0.9f);
    const FLinearColor Yellow(1.0f, 0.85f, 0.1f, 0.9f);
    const FLinearColor Green(0.3f, 1.0f, 0.3f, 0.9f);

    const FVector2D Size = Geometry.GetLocalSize();
    DrawBox(FBox2D(FVector2D(ArmorLeaderDebugGap), Size - FVector2D(ArmorLeaderDebugGap)), White);
    for (const FBox2D& Block : ArmorLeaderBlockScratch)
    {
        DrawBox(Block, Red);
    }
    for (const UTerTargetInfoWidget* Armor : ArmorWidgets)
    {
        if (!IsValid(Armor) || !Armor->ArmorLeaderAnchor.IsSet() || !Armor->InfoPanel) continue;
        const FVector2D Bone = Armor->ArmorLeaderAnchor.GetValue();
        DrawMark(Bone, 3.0, White);
        if (!Armor->ArmorLeaderAltDirection.IsNearlyZero())
        {
            const FVector2D Elbow = Bone + Armor->ArmorLeaderAltDirection * Armor->ArmorLeaderAltElbowDistance;
            DrawLine(Bone, Elbow, Yellow);
            DrawMark(Elbow, 4.0, Yellow);
        }
        if (!Armor->ArmorLeaderDirection.IsNearlyZero())
        {
            // 배치가 고른 방향(기본 또는 반대쪽)이 ArmorLeaderDirection에 들어 있다.
            const double Distance = Armor->bArmorLeaderUseAlt
                ? Armor->ArmorLeaderAltElbowDistance : Armor->ArmorLeaderElbowDistance;
            const FVector2D Elbow = Bone + Armor->ArmorLeaderDirection * Distance;
            DrawLine(Bone, Elbow, Armor->bArmorLeaderUseAlt ? Yellow : Cyan);
            DrawMark(Elbow, 4.0, Armor->bArmorLeaderUseAlt ? Yellow : Cyan);
        }
        if (Armor->ArmorLeaderGoal.IsSet())
        {
            const FVector2D PanelSize = Armor->InfoPanel->GetDesiredSize();
            const FVector2D Goal = Armor->ArmorLeaderGoal.GetValue();
            DrawBox(FBox2D(Goal, Goal + PanelSize), Green);
            FVector2D Start, Bend, End, Connection;
            Armor->BuildArmorLeaderRoute(Goal, PanelSize, Start, Bend, End, Connection);
            DrawMark(Bend, 5.0, Green);
        }
        else if (Armor->ArmorDockPhase == EArmorDockPhase::Leader)
        {
            DrawLine(Bone - FVector2D(8.0), Bone + FVector2D(8.0), Red);
            DrawLine(Bone + FVector2D(-8.0, 8.0), Bone + FVector2D(8.0, -8.0), Red);
        }
    }
    return Layer;
}
#endif

int32 UTerTargetInfoWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
    const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
    const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    int32 LastLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect,
        OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
    LastLayer = PaintGlyphText(Args, MyCullingRect, OutDrawElements, LastLayer,
        InWidgetStyle, bParentEnabled);
#if !UE_BUILD_SHIPPING
    if (!ParentHUD.IsValid() && bTargetInfoEnabled && CVarTerTargetInfoDebugArmorLayout.GetValueOnGameThread() != 0)
    {
        LastLayer = PaintArmorLayoutDebug(AllottedGeometry, OutDrawElements, LastLayer);
    }
#endif
    if (!ScreenBounds.bIsValid || MarkerPhase == ETerTargetMarkerPhase::None) return LastLayer;
    const float Scale = FMath::Max(AllottedGeometry.Scale, UE_SMALL_NUMBER);
    if (ArmorDockPhase == EArmorDockPhase::Docked) return LastLayer;
    if (ArmorDockPhase == EArmorDockPhase::Leader)
    {
        PaintInfoBorder(AllottedGeometry, OutDrawElements, LastLayer + 1,
            InWidgetStyle.GetColorAndOpacityTint());
    }
    if (!IsHealthInfoFixed() && InfoPanel && InfoPanel->IsVisible() && InfoLineProgress > 0.0f)
    {
        const FVector2D Size = InfoPanel->GetDesiredSize();
        const FVector2D Min = GetInfoPanelPosition(AllottedGeometry);
        const double Thickness = GetLeaderThickness() / Scale;
        const double Width = Size.X * InfoLineProgress;
        const bool bFromLeft = Min.X + Size.X * 0.5 >= ScreenBounds.GetCenter().X;
        const FVector2D Position(Min.X + (bFromLeft ? 0.0 : Size.X - Width),
            Min.Y + (Size.Y - Thickness) * LeaderConnectionVerticalRatio);
        FLinearColor LineColor = LeaderMID
            ? LeaderMID->K2_GetVectorParameterValue(TEXT("MarkerColor")) : MarkerColor;
        if (ArmorFocusPhase != EArmorFocusPhase::None) LineColor.A *= GetArmorFocusOpacity();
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
    bHasInfoPosition = false;
    ResetMarkerAnimation();
    bWasInfoBorderAttached = bHadBorder;
}

void UTerTargetInfoWidget::SetCornerScanSettings(FTerTargetCornerScanSettings Settings)
{
    CornerScan = Settings;
    ArmorRevealElapsed = 0.0f;
    ResetMarkerAnimation();
}

void UTerTargetInfoWidget::SetArmorPresentation(FTerTargetInfoPresentation Settings)
{
    ArmorPresentation = Settings;
    if (InfoKind == ETerTargetInfoKind::Armor)
    {
        const bool bHadBorder = bWasInfoBorderAttached;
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
    // 배치 모드를 바꿔도 현재 위치를 유지하여 새 목적지까지 보간한다.
    bInfoDetached = false;
}

ETerTargetHealthPlacement UTerTargetInfoWidget::GetEffectiveHealthBarPlacement() const
{
    if (const FTerTargetInfoScanSequence* Sequence = GetScanSequence(); Sequence && !ParentHUD.IsValid()
        && ((ScanExitAt >= 0.0f && ScanElapsed >= ScanExitAt) || bTargetChangeAnimation))
    {
        return Sequence->FinalHealthPlacement == ETerTargetInfoFinalHealthPlacement::ScreenTopCenter
            ? ETerTargetHealthPlacement::ScreenTopCenter : ETerTargetHealthPlacement::AboveTarget;
    }
    if (const UTerTargetInfoProfile* Profile = GetTargetProfile();
        Profile && !ParentHUD.IsValid())
    {
        switch (Profile->HealthMode)
        {
        case ETerTargetInfoHealthMode::ScreenTopCenter: return ETerTargetHealthPlacement::ScreenTopCenter;
        case ETerTargetInfoHealthMode::AboveTarget: return ETerTargetHealthPlacement::AboveTarget;
        case ETerTargetInfoHealthMode::LeaderLine: return ETerTargetHealthPlacement::LeaderLine;
        default: break;
        }
    }
    const UTerTargetInfoViewModel* Target = GetLockOnTarget();
    if (!DefaultProfile.IsValid() && Target
        && (Target->TargetRankTag == TerCombatGameplayTags::Character_Type_Enemy_Elite
        || Target->TargetRankTag == TerCombatGameplayTags::Character_Type_Enemy_Normal))
    {
        return ETerTargetHealthPlacement::AboveTarget;
    }
    if (BossViewModel && Target && Target->GetTargetActor() != BossViewModel->GetTargetActor())
    {
        return OtherTargetPlacementDuringBoss;
    }
    if (Target)
    {
        if (const ETerTargetHealthPlacement* Placement = HealthPlacementByRank.Find(Target->TargetRankTag))
        {
            return *Placement;
        }
    }
    return HealthBarPlacement;
}

void UTerTargetInfoWidget::BindBossHealthPanel(UUserWidget* Panel)
{
    BossHealthPanel = Panel;
    RefreshBossHealthPanel();
}

void UTerTargetInfoWidget::RefreshBossHealthPanel()
{
    bBossPanelShown = ShouldShowBossHealthPanel();
    if (BossHealthPanel)
    {
        BossHealthPanel->SetRenderOpacity(1.0f);
        BossHealthPanel->SetVisibility(bBossPanelShown
            ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }
    OnBossTargetChanged(bBossPanelShown ? BossViewModel.Get() : nullptr);
}

void UTerTargetInfoWidget::HandleBossEncounter(FGameplayTag Channel, const FTerBossEncounterMessage& Message)
{
    if (ParentHUD.IsValid() || Message.PlayerController != GetOwningPlayer()
        || !IsValid(Message.BossActor))
    {
        return;
    }
    // 같은 보스의 스냅샷은 기존 VM과 델리게이트를 유지한다.
    if (BossViewModel && BossViewModel->GetTargetActor() == Message.BossActor) return;
    ITerTargetInfoProvider* Provider = Cast<ITerTargetInfoProvider>(Message.BossActor);
    if (!Provider) return;
    UTerTargetInfoViewModel* Model = Provider->CreateTargetInfoViewModel(this);
    if (!Model || Model->Health <= 0.0f
        || Model->TargetRankTag != TerCombatGameplayTags::Character_Type_Enemy_Boss) return;
    ClearBossEncounter();
    BossViewModel = Model;
    BossProfileSource = Message.BossActor->FindComponentByClass<UTerTargetInfoProfileComponent>();
    BossViewModel->OnInfoChanged.AddUniqueDynamic(this, &ThisClass::HandleBossHealthChanged);
    Message.BossActor->OnDestroyed.AddUniqueDynamic(this, &ThisClass::HandleBossDestroyed);
    bInfoDetached = false;
    bHealthAtScreenTop = false;
    RefreshBossHealthPanel();
}

void UTerTargetInfoWidget::ClearBossEncounter()
{
    if (BossViewModel)
    {
        BossViewModel->OnInfoChanged.RemoveDynamic(this, &ThisClass::HandleBossHealthChanged);
        if (AActor* Actor = BossViewModel->GetTargetActor())
        {
            Actor->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleBossDestroyed);
        }
        BossViewModel = nullptr;
        BossProfileSource.Reset();
        bInfoDetached = false;
        bHealthAtScreenTop = false;
        RefreshBossHealthPanel();
    }
    else if (BossHealthPanel)
    {
        BossHealthPanel->SetVisibility(ESlateVisibility::Collapsed);
    }
}

void UTerTargetInfoWidget::HandleBossHealthChanged()
{
    if (BossViewModel && BossViewModel->Health <= 0.0f) ClearBossEncounter();
}

void UTerTargetInfoWidget::HandleBossDestroyed(AActor* Actor)
{
    ClearBossEncounter();
}

bool UTerTargetInfoWidget::ShouldShowBossHealthPanel() const
{
    if (!BossViewModel)
    {
        return false;
    }
    const UTerTargetInfoProfileComponent* Source = BossProfileSource.Get();
    const UTerTargetInfoProfile* Profile = Source ? Source->GetLoadedProfile() : nullptr;
    if (!Profile)
    {
        Profile = DefaultProfile.Get();
    }
    if (!Profile)
    {
        return true;
    }

    const UTerTargetInfoViewModel* Target = GetLockOnTarget();
    const bool bBossSelected = bTargetInfoEnabled && Target
        && Target->GetTargetActor() == BossViewModel->GetTargetActor();
    if (bBossSelected && GetScanSequence())
    {
        return GetEffectiveHealthBarPlacement() == ETerTargetHealthPlacement::ScreenTopCenter
            && !UsesCombinedArmor();
    }
    return Profile->HealthMode != ETerTargetInfoHealthMode::AboveTarget
        && Profile->HealthMode != ETerTargetInfoHealthMode::LeaderLine
        && (!bBossSelected || Profile->ScanSequence.ArmorPlacement != ETerTargetInfoArmorPlacement::Combined);
}

bool UTerTargetInfoWidget::UsesBossHealthPanel() const
{
    const UTerTargetInfoViewModel* Target = GetLockOnTarget();
    return !ParentHUD.IsValid() && BossHealthPanel && ShouldShowBossHealthPanel() && Target
        && Target->GetTargetActor() == BossViewModel->GetTargetActor();
}

bool UTerTargetInfoWidget::IsHealthInfoFixed() const
{
    if (bHealthAtScreenTop) return true;
    if (GetScanSequence() && !ParentHUD.IsValid())
    {
        return GetEffectiveHealthBarPlacement() != ETerTargetHealthPlacement::LeaderLine;
    }
    const FTerTargetInfoPresentation& Settings = GetPresentation();
    // 축소형 마크 박스는 상자가 있을 때 부착하고, Shrink부터 선택한 최종 배치로 전환한다.
    if (Settings.DisplayMode == ETerTargetInfoDisplayMode::MarkerBox
        && MarkerPhase < ETerTargetMarkerPhase::Shrink) return false;
    return !ParentHUD.IsValid() && InfoKind == ETerTargetInfoKind::WholeTarget
        && GetEffectiveHealthBarPlacement() != ETerTargetHealthPlacement::LeaderLine;
}

bool UTerTargetInfoWidget::IsInfoAttached() const
{
    if (bHealthAtScreenTop || GetScanSequence()) return false;
    if (ArmorDockPhase != EArmorDockPhase::Leader) return false;
    const FTerTargetInfoPresentation& Settings = GetPresentation();
    if (MarkerPhase >= ETerTargetMarkerPhase::Shrink) return false;
    return Settings.DisplayMode == ETerTargetInfoDisplayMode::MarkerBox
        || (Settings.LeaderStart == ETerTargetLeaderStartMode::AttachedThenDetach
            && !bInfoDetached);
}

// --- Target 제어 / 정보 갱신 ---------------------------------------------------------------------------

void UTerTargetInfoWidget::SetLockOnTarget(UTerTargetInfoViewModel* NewTarget)
{
    if (!IsValid(NewTarget))
    {
        NewTarget = nullptr;
    }
    UTerTargetInfoViewModel* PreviousTarget = GetLockOnTarget();
    bClearTargetAfterHide = false;
    if (NewTarget && NewTarget == PreviousTarget) return;
    bReusingCompletedLockOnEntry = false;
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
    TargetViewModel = NewTarget;
    AActor* TargetActor = NewTarget ? NewTarget->GetTargetActor() : nullptr;
    TargetProfileSource = !ParentHUD.IsValid() && TargetActor
        ? TargetActor->FindComponentByClass<UTerTargetInfoProfileComponent>() : nullptr;
    ActiveTargetProfile.Reset();
    ProfileMesh.Reset();
    ProfileAreaBones.Reset();
    ProfileHealthBone = NAME_None;
    ProfileHealthScreenLocation.Reset();
    ArmorReferenceScreenBounds.Reset();
    RefreshTargetProfile();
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

void UTerTargetInfoWidget::HandleLockOnTargetChangedMessage(FGameplayTag,
    const FTerLockOnTargetChangedMessage& Message)
{
    if (ParentHUD.IsValid() || Message.PlayerController != GetOwningPlayer()) return;
    if (!Message.TargetViewModel)
    {
        ResetArmorSelectionIndicator();
        HideLockOnTarget();
        return;
    }
    Message.TargetViewModel->SetSelectedArmorEntryId(Message.SelectedArmorEntryId);
    // 동일 적의 부위 선택은 목록의 선택바만 이동시킨다. 진입 연출과 합류 상태를 재시작하지 않는다.
    if (GetLockOnTarget() == Message.TargetViewModel && bTargetInfoEnabled) return;
    ResetArmorSelectionIndicator();
    SetLockOnTarget(Message.TargetViewModel);
    SetTargetInfoEnabled(true);
    if (Message.bHasCompletedEntry)
    {
        PlayTargetChangeAnimation();
        bReusingCompletedLockOnEntry = true;
        bToggleAnimating = false;
        SetRenderOpacity(1.0f);
    }
    else
    {
        PlayLockOnAnimation();
    }
}

void UTerTargetInfoWidget::ClearLockOnTarget()
{
    SetLockOnTarget(nullptr);
}

void UTerTargetInfoWidget::HideLockOnTarget()
{
    ResetArmorSelectionIndicator();
    // 대상/바운드/텍스트는 마지막 프레임을 유지하고, 완료 판정은 즉시 중단한다.
    bLockOnEntryPending = false;
    bClearTargetAfterHide = true;
    SetTargetInfoEnabled(false);
    if (!bToggleAnimating)
    {
        ClearLockOnTarget();
    }
}

UTerTargetInfoViewModel* UTerTargetInfoWidget::GetLockOnTarget() const
{
    return TargetViewModel;
}

bool UTerTargetInfoWidget::GetTargetScreenBounds(FVector2D& Min, FVector2D& Max) const
{
    Min = ScreenBounds.bIsValid ? ScreenBounds.Min : FVector2D::ZeroVector;
    Max = ScreenBounds.bIsValid ? ScreenBounds.Max : FVector2D::ZeroVector;
    return ScreenBounds.bIsValid;
}

void UTerTargetInfoWidget::HandleInfoChanged()
{
    UTerTargetInfoViewModel* Target = GetLockOnTarget();
    if (NormalArmorLayout)
    {
        const UTerTargetInfoProfile* Profile = GetTargetProfile();
        const bool bShowArmor = Target && Target->MaxTotalArmor > 0.0f
            && (Profile ? UsesCombinedArmor()
                : Target->TargetRankTag == TerCombatGameplayTags::Character_Type_Enemy_Normal);
        NormalArmorLayout->SetVisibility(bShowArmor
            ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (bShowArmor)
        {
            const auto* Gauge = Cast<UUserWidget>(
                NormalArmorLayout->GetWidgetFromName(TEXT("NormalArmorGauge")));
            if (auto* Bar = Gauge ? Cast<UProgressBar>(
                Gauge->GetWidgetFromName(TEXT("ProgressBar_367"))) : nullptr)
            {
                Bar->SetPercent(Target->TotalArmorPercent);
            }
        }
    }
    RefreshTargetDistanceText();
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
    const UTerArmorInfoWidget* Armor = Cast<UTerArmorInfoWidget>(this);
    if (Armor && Armor->IsSignalLossCollapsed()) return;
    if (bEnabled) bClearTargetAfterHide = false;
    const bool bChanged = bEnabled != bTargetInfoEnabled;
    if (bEnabled && !bTargetInfoEnabled)
    {
        // 락온 표시를 켤 때마다 Corner Scan을 처음부터 재생한다.
        const UTerTargetInfoWidget* Parent = ParentHUD.Get();
        if (Parent && Parent->bTargetChangeAnimation && !GetScanSequence()) PlayTargetChangeAnimation();
        else PlayLockOnAnimation();
        ArmorRevealElapsed = 0.0f;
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
    AvoidanceMeshCaches.Remove(Actor);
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
    AvoidanceMeshCaches.Reset();
    BoundsCachedPawn.Reset();
    AvoidanceWidgets.Reset();
    ExtraAvoidanceBounds.Reset();
    ExtraActorAvoidanceBounds.Reset();
}

// --- 프레임 갱신 / Armor 자식 관리 ------------------------------------------------------------------------

void UTerTargetInfoWidget::UpdateDisplay(const FGeometry& Geometry, float DeltaTime)
{
    // 같은 프레임에 다시 갱신하더라도 새 카메라/대상의 투영은 이전 갱신과 섞지 않는다.
    for (auto& Cache : BoundsProjectionCache) Cache.Reset();
    BoundsProjectionFrame = MAX_uint64;
    const UTerTargetInfoProfile* PreviousProfile = ActiveTargetProfile.Get();
    RefreshTargetProfile();
    if (PreviousProfile != ActiveTargetProfile.Get())
    {
        ClearArmorWidgets();
        if (bReusingCompletedLockOnEntry) PlayTargetChangeAnimation();
        else if (GetScanSequence()) ResetMarkerAnimation();
        HandleInfoChanged();
    }
    UpdateScreenBounds(Geometry);
    UpdateMarker(DeltaTime);
    UpdateCornerScanMarker(Geometry, DeltaTime);
    UpdateMarkerInfo(DeltaTime);
    UpdateHealthDocking(Geometry, DeltaTime);
    if (BossHealthPanel && bBossPanelShown != ShouldShowBossHealthPanel())
    {
        RefreshBossHealthPanel();
    }
    UpdateInfoPlacement(Geometry, DeltaTime);
    UpdateLeader(Geometry, DeltaTime);
    UpdateInfoReveal(DeltaTime);
    UpdateTextReveal(DeltaTime);
}

void UTerTargetInfoWidget::CreateArmorWidgets(UTerTargetInfoViewModel* Target)
{
    const FTerTargetInfoScanSequence* Sequence = GetScanSequence();
    if (!Sequence && Target->TargetRankTag == TerCombatGameplayTags::Character_Type_Enemy_Normal)
    {
        bArmorWidgetsCreated = true;
        return;
    }
    TArray<int32> ArmorIndices;
    ArmorIndices.Reserve(Target->ArmorViewModels.Num());
    for (int32 Index = 0; Index < Target->ArmorViewModels.Num(); ++Index)
    {
        if (!Sequence || IsValid(Target->ArmorViewModels[Index])) ArmorIndices.Add(Index);
    }
    // 무작위 시작 지연은 먼저 배정하고, 화면 배치 순서는 생성 완료 후 한 번 정렬한다.
    for (int32 Index = ArmorIndices.Num() - 1; !Sequence && Index > 0; --Index)
    {
        ArmorIndices.Swap(Index, FMath::RandRange(0, Index));
    }
    float RandomDelay = 0.0f;
    UClass* PanelClass = ArmorWidgetClass.Get();
    if (!PanelClass)
    {
        bArmorWidgetsCreated = true;
        return;
    }
    for (int32 Index = 0; Index < ArmorIndices.Num(); ++Index)
    {
        UUserWidget* Root = CreateWidget<UUserWidget>(GetOwningPlayer(), PanelClass);
        UTerTargetInfoWidget* Widget = Cast<UTerTargetInfoWidget>(
            UTerHUDSurfaceWidget::FindHUDContent(Root));
        if (!Widget) continue;
        if (Root != Widget) Widget->SetHUDRoot(Root);
        Widget->ParentHUD = this;
        Widget->ArmorIndex = ArmorIndices[Index];
        const FVector2D Interval = Widget->CornerScan.ArmorInterval;
        const float IntervalMin = FMath::Max(0.0, FMath::Min(Interval.X, Interval.Y));
        const float IntervalMax = FMath::Max(double(IntervalMin),
            FMath::Max(Interval.X, Interval.Y));
        if (!Sequence && Index > 0)
        {
            RandomDelay += FMath::FRandRange(IntervalMin, IntervalMax);
        }
        Widget->ArmorStartDelay = RandomDelay;
        Widget->SetLockOnTarget(Target);
        Widget->AddHUDToPlayerScreen();
        Widget->SetTargetInfoEnabled(false);
        ArmorWidgets.Add(Widget);
    }
    ArmorWidgets.Sort([](const UTerTargetInfoWidget& A, const UTerTargetInfoWidget& B)
    {
        return A.ArmorIndex < B.ArmorIndex;
    });
    bArmorWidgetsCreated = true;
}

void UTerTargetInfoWidget::UpdateArmorWidgets(const FGeometry& Geometry, float DeltaTime)
{
    const FTerTargetInfoScanSequence* Sequence = GetScanSequence();
    const bool bInstantArmor = Sequence && !Sequence->bArmorAnimationEnabled;
    UTerTargetInfoViewModel* Target = GetLockOnTarget();
    if (!Target || InfoKind == ETerTargetInfoKind::Armor || !GetOwningPlayer())
    {
        ClearArmorWidgets();
        return;
    }
    if (Sequence && Sequence->ArmorPlacement == ETerTargetInfoArmorPlacement::None)
    {
        if (!bArmorWidgetsCreated || !ArmorWidgets.IsEmpty())
        {
            ClearArmorWidgets();
            bArmorWidgetsCreated = true;
        }
        return;
    }
    if (!bArmorWidgetsCreated)
    {
        CreateArmorWidgets(Target);
        if (bReusingCompletedLockOnEntry)
        {
            LastArmorFocusSelection = Target->SelectedArmorEntryId;
        }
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
            || !Target->ArmorViewModels.IsValidIndex(Widget->ArmorIndex))
        {
            Widget->ClearLockOnTarget();
            Widget->RemoveFromParent();
            ArmorWidgets.RemoveAt(Index);
        }
    }
    const bool bCanStartArmor = Sequence ? ScanElapsed >= Sequence->GetEntranceEndTime()
        : MarkerPhase >= ETerTargetMarkerPhase::Hold;
    if (bCanStartArmor && !bInstantArmor) ArmorRevealElapsed += FMath::Max(0.0f, DeltaTime);
    ArmorPanelScratch.Reset();
    OrderedArmorScratch.Reset();
    ArmorPanelScratch.Reserve(ArmorWidgets.Num() + 1);
    OrderedArmorScratch.Reserve(ArmorWidgets.Num());
    const ETerArmorSignalLossPlacement SignalLossPlacement = Sequence
        ? Sequence->SignalLossPlacement : ETerArmorSignalLossPlacement::BesideBone;
    const FVector2D HUDSize = Geometry.GetLocalSize();
    for (UTerTargetInfoWidget* Widget : ArmorWidgets)
    {
        UTerArmorInfoWidget* Armor = Cast<UTerArmorInfoWidget>(Widget);
        if (Armor && !Armor->IsSignalLossCollapsed())
        {
            UTerArmorInfoViewModel* Model = Target->ArmorViewModels[Widget->ArmorIndex].Get();
            if (Model && Model->bDepleted)
            {
                const bool bUseDockedRow = SignalLossPlacement == ETerArmorSignalLossPlacement::ScreenTopCenter;
                const bool bHasBelowHealthRow = Sequence
                    && Sequence->ArmorPlacement == ETerTargetInfoArmorPlacement::BelowHealth
                    && Widget->ArmorDockPhase == EArmorDockPhase::Docked
                    && Widget->InfoPanel && Widget->bHasInfoPosition;
                if (SignalLossPlacement == ETerArmorSignalLossPlacement::Disabled || (bUseDockedRow && !bHasBelowHealthRow))
                {
                    Armor->CollapseSignalLoss();
                    Widget->ArmorFocusPhase = EArmorFocusPhase::None;
                    continue;
                }
                if (!bUseDockedRow && Widget->InfoPanel && HUDSize.GetMin() > 0.0)
                {
                    TOptional<FVector2D> Position;
                    if (const AActor* TargetActor = Target->GetTargetActor())
                    {
                        APlayerController* Player = GetOwningPlayer();
                        const FVector2D Viewport = UWidgetLayoutLibrary::GetViewportSize(this);
                        FVector Anchor;
                        FVector BoundsMin, BoundsMax;
                        bool bHasAnchor = Model->TryGetLeaderWorldLocation(Anchor);
                        if (!bHasAnchor && Model->GetWorldBounds(BoundsMin, BoundsMax))
                        {
                            Anchor = (BoundsMin + BoundsMax) * 0.5;
                            bHasAnchor = true;
                        }
                        FVector2D Pixels;
                        if (bHasAnchor && Player && Viewport.GetMin() > 0.0
                            && Player->ProjectWorldLocationToScreen(Anchor, Pixels, false))
                        {
                            Armor->SetCompactLayout(false);
                            const FVector2D PanelSize = Widget->InfoPanel->GetDesiredSize();
                            const bool bRight = FVector::DotProduct(Anchor - TargetActor->GetActorLocation(),
                                TargetActor->GetActorRightVector()) >= 0.0;
                            const double Offset = Sequence ? FMath::Max(0.0f, Sequence->ArmorSignalLossOffsetPixels) : 0.0;
                            Pixels.X += bRight ? Offset : -Offset;
                            Position = Pixels * (HUDSize / Viewport)
                                - FVector2D(bRight ? 0.0 : PanelSize.X, PanelSize.Y * 0.5);
                        }
                    }
                    if (Position.IsSet())
                    {
                        Widget->InfoPositionRatio = Position.GetValue() / HUDSize;
                        Widget->bHasInfoPosition = true;
                        Widget->SetInfoPanelPosition(Position.GetValue());
                    }
                }
            }
        }
        if (Armor && Armor->UpdateSignalLoss(DeltaTime))
        {
            Widget->ArmorFocusPhase = EArmorFocusPhase::None;
            Widget->UpdateCornerScanMarker(Geometry, DeltaTime);
            if (Widget->InfoPanel && Widget->InfoPanel->IsVisible())
            {
                const FVector2D Min = Widget->GetInfoPanelPosition(Geometry);
                ArmorPanelScratch.Add(FBox2D(Min, Min + Widget->InfoPanel->GetDesiredSize()));
            }
            continue;
        }
        if (!bInstantArmor)
        {
            Widget->UpdateScreenBounds(Geometry);
            if (Sequence) Widget->ArmorLeaderClipBounds = Widget->GetLeaderStartBounds(Geometry.Scale);
        }
        // 투영/배치 실패는 그리기만 숨긴다. 이미 시작한 항목의 합류 시계는 계속 진행한다.
        OrderedArmorScratch.Add(Widget);
    }
    bArmorOrderUpdated = false;
    if (Sequence && bCanStartArmor && !bInstantArmor)
    {
        UpdateArmorScreenOrder(Geometry, DeltaTime, *Sequence);
        UpdateArmorLeaderLayout(Geometry, *Sequence);
    }
    if (!bInstantArmor) UpdateArmorFocusSelection();
    if (InfoPanel && InfoPanel->IsVisible())
    {
        const FVector2D Min = GetInfoPanelPosition(Geometry);
        ArmorPanelScratch.Add(FBox2D(Min, Min + InfoPanel->GetDesiredSize()));
    }
    for (UTerTargetInfoWidget* Widget : OrderedArmorScratch)
    {
        if ((bInstantArmor || bReusingCompletedLockOnEntry) && Widget->ArmorDockPhase == EArmorDockPhase::Leader
            && !Widget->bArmorDockedOnce && Widget->ArmorFocusPhase == EArmorFocusPhase::None)
        {
            const int32 InitialDockOrder = Widget->ArmorDockOrder;
            Widget->SetTargetInfoEnabled(true);
            Widget->ArmorDockOrder = InitialDockOrder;
            Widget->SkipArmorEntryToDock(Geometry);
            Widget->bToggleAnimating = false;
            Widget->SetRenderOpacity(1.0f);
        }
        else if (!Widget->bTargetInfoEnabled
            && (!bCanStartArmor || ArmorRevealElapsed < Widget->ArmorStartDelay))
        {
            continue;
        }
        const int32 InitialDockOrder = Widget->ArmorDockOrder;
        Widget->SetTargetInfoEnabled(true);
        if (Sequence) Widget->ArmorDockOrder = InitialDockOrder;
        if (bInstantArmor)
        {
            Widget->bToggleAnimating = false;
            Widget->SetRenderOpacity(1.0f);
            Widget->UpdateArmorDockPlacement(Geometry, 0.0f);
            Widget->UpdateTextReveal(0.0f);
            continue;
        }
        Widget->ExtraAvoidanceBounds.Append(ArmorPanelScratch);
        Widget->UpdateMarker(DeltaTime);
        Widget->UpdateInfoPlacement(Geometry, DeltaTime);
        Widget->UpdateArmorFocus(Geometry, DeltaTime);
        Widget->UpdateArmorDocking(Geometry, DeltaTime);
        Widget->UpdateLeader(Geometry, DeltaTime);
        Widget->UpdateInfoReveal(DeltaTime);
        if (Widget->ArmorFocusPhase != EArmorFocusPhase::None)
        {
            Widget->LeaderAlpha = Widget->bLeaderVisible ? Widget->GetArmorFocusOpacity() : 0.0f;
            Widget->InfoLineProgress = Widget->ArmorFocusPhase == EArmorFocusPhase::MovingOut ? 0.0f : 1.0f;
        }
        Widget->UpdateCornerScanMarker(Geometry, DeltaTime);
        Widget->UpdateTextReveal(DeltaTime);
        if (Widget->InfoPanel)
        {
            // 보간·등장 중에도 다음 패널은 이 패널의 최종 목표 위치를 피한다.
            if (Sequence && Widget->ArmorDockPhase == EArmorDockPhase::Leader
                && !Widget->bInfoFallback && Widget->ArmorPanelGoalRatio.IsSet())
            {
                const FVector2D Goal = Widget->ArmorPanelGoalRatio.GetValue() * Geometry.GetLocalSize();
                ArmorPanelScratch.Add(FBox2D(Goal, Goal + Widget->InfoPanel->GetDesiredSize()));
            }
            else if (Widget->InfoPanel->IsVisible())
            {
                const FVector2D Min = Widget->GetInfoPanelPosition(Geometry);
                ArmorPanelScratch.Add(FBox2D(Min, Min + Widget->InfoPanel->GetDesiredSize()));
            }
        }
    }

    if (bLockOnEntryPending && !bInstantArmor && !ArmorWidgets.IsEmpty())
    {
        float RemainingDockTime = 0.0f;
        bool bAllDocking = true;
        for (const UTerTargetInfoWidget* Widget : ArmorWidgets)
        {
            if (!IsValid(Widget) || Widget->bArmorDockedOnce) continue;
            if (const UTerArmorInfoWidget* Armor = Cast<UTerArmorInfoWidget>(Widget);
                Armor && Armor->IsSignalLossCollapsed()) continue;
            if (Widget->ArmorDockPhase != EArmorDockPhase::Moving)
            {
                bAllDocking = false;
                break;
            }
            const float DockDuration = Sequence
                ? FMath::Max(0.05f, Widget->ArmorDockMoveDuration) : Widget->ArmorDockMoveDuration;
            RemainingDockTime = FMath::Max(RemainingDockTime, DockDuration - Widget->ArmorDockElapsed);
        }
        if (bAllDocking)
        {
            if (APawn* Pawn = GetOwningPlayerPawn())
            {
                if (UTerLockOnComponent* LockOn = Pawn->FindComponentByClass<UTerLockOnComponent>())
                {
                    LockOn->SetLockOnHighlightRemaining(Target->GetTargetActor(), RemainingDockTime);
                }
            }
        }
    }
}

void UTerTargetInfoWidget::ClearArmorWidgets()
{
    ResetArmorSelectionIndicator();
    for (UTerTargetInfoWidget* Widget : ArmorWidgets)
    {
        if (!IsValid(Widget)) continue;
        Widget->ClearLockOnTarget();
        Widget->RemoveFromParent();
    }
    ArmorWidgets.Reset();
    OrderedArmorScratch.Reset();
    ArmorPanelScratch.Reset();
    bArmorWidgetsCreated = false;
    ArmorRevealElapsed = 0.0f;
    ArmorReorderElapsed = 0.0f;
    bArmorOrderCaptured = false;
    bCombinedArmorRevealed = false;
    NextArmorDockOrder = 0;
    LastArmorFocusSelection = PendingArmorFocusSelection = NAME_None;
}

// --- 아머 합류 / 체력 패널 공간 확보 -------------------------------------------------------------------

void UTerTargetInfoWidget::UpdateArmorFocusSelection()
{
    const UTerTargetInfoViewModel* Target = GetLockOnTarget();
    if (!Target) return;
    const FName Selection = Target->SelectedArmorEntryId;
    if (Selection != LastArmorFocusSelection)
    {
        LastArmorFocusSelection = PendingArmorFocusSelection = Selection;
        for (UTerTargetInfoWidget* Widget : ArmorWidgets)
        {
            if (IsValid(Widget) && Widget->ArmorFocusPhase != EArmorFocusPhase::None)
            {
                Widget->ReturnArmorFocus();
            }
        }
    }
    if (PendingArmorFocusSelection.IsNone()) return;
    for (UTerTargetInfoWidget* Widget : ArmorWidgets)
    {
        if (!IsValid(Widget) || !Target->ArmorViewModels.IsValidIndex(Widget->ArmorIndex)) continue;
        const UTerArmorInfoViewModel* Model = Target->ArmorViewModels[Widget->ArmorIndex];
        if (!Model || Model->EntryId != PendingArmorFocusSelection) continue;
        if (Model->bDepleted || (!GetScanSequence()
            && Widget->ArmorEndMode != ETerArmorInfoEndMode::DockBelowHealth)
            || Widget->BeginArmorFocus()) PendingArmorFocusSelection = NAME_None;
        return;
    }
}

bool UTerTargetInfoWidget::BeginArmorFocus()
{
    UTerArmorInfoWidget* Armor = Cast<UTerArmorInfoWidget>(this);
    if (ArmorDockPhase != EArmorDockPhase::Docked || !Armor || !bHasInfoPosition) return false;
    if (!Armor->SetCompactLayout(false)) return false;
    ArmorFocusStartRatio = InfoPositionRatio;
    ArmorPanelGoalRatio.Reset();
    ArmorFocusElapsed = 0.0f;
    ArmorFocusPhase = EArmorFocusPhase::MovingOut;
    ArmorDockPhase = EArmorDockPhase::Leader;
    // 재선택은 생성 연출·복호화 시계를 재시작하지 않고 완성된 마커와 선만 다시 표시한다.
    MarkerPhase = ETerTargetMarkerPhase::Settled;
    ScanElapsed = GetScanEraseStartTime() + GetScanEraseDuration();
    MarkerExpansion = 1.0f;
    bInfoDetached = true;
    InfoRevealPhase = EInfoRevealPhase::Complete;
    if (APawn* Pawn = GetOwningPlayerPawn())
    {
        if (UTerLockOnComponent* LockOn = Pawn->FindComponentByClass<UTerLockOnComponent>())
        {
            const UTerTargetInfoViewModel* Target = GetLockOnTarget();
            if (Target && Target->ArmorViewModels.IsValidIndex(ArmorIndex))
            {
                if (const UTerArmorInfoViewModel* Model = Target->ArmorViewModels[ArmorIndex].Get())
                {
                    const float MinMove = GetScanSequence() ? 0.05f : 0.0f;
                    LockOn->StartArmorFocusHighlight(Model->EntryId, FMath::Max(MinMove, ArmorFocusMoveDuration)
                        + FMath::Max(0.0f, ArmorFocusBlinkDuration) + GetArmorFocusHoldDuration()
                        + FMath::Max(MinMove, ArmorDockMoveDuration));
                }
            }
        }
    }
    ResetLeaderAnimation();
    return true;
}

void UTerTargetInfoWidget::ReturnArmorFocus()
{
    if (ArmorFocusPhase == EArmorFocusPhase::None) return;
    UTerArmorInfoWidget* Armor = Cast<UTerArmorInfoWidget>(this);
    if (!Armor || !Armor->SetCompactLayout(true)) return;
    ArmorFocusPhase = EArmorFocusPhase::None;
    ArmorDockStartRatio = InfoPositionRatio;
    ArmorDockElapsed = 0.0f;
    ArmorDockLeaderAlpha = 0.0f;
    ArmorDockPhase = EArmorDockPhase::Moving;
    LeaderAlpha = 0.0f;
    InfoLineProgress = 0.0f;
    // 기존 DockOrder를 보존해 처음 합류했던 행 위치로 복귀한다.
}

void UTerTargetInfoWidget::UpdateArmorFocus(const FGeometry& Geometry, float DeltaTime)
{
    if (ArmorFocusPhase == EArmorFocusPhase::None) return;
    // 패널을 배치할 수 없어도 선택한 부위의 코너스캔과 화면 효과는 유지한다.
    ArmorFocusElapsed += FMath::Max(0.0f, DeltaTime);
    if (ArmorFocusPhase == EArmorFocusPhase::MovingOut)
    {
        const float MoveDuration = GetScanSequence() ? FMath::Max(0.05f, ArmorFocusMoveDuration) : ArmorFocusMoveDuration;
        const FVector2D Size = Geometry.GetLocalSize();
        if (!bInfoFallback && Size.X > 0.0 && Size.Y > 0.0)
        {
            const float Time = MoveDuration > 0.0f ? ArmorFocusElapsed / MoveDuration : 1.0f;
            const FVector2D GoalRatio = ArmorPanelGoalRatio.Get(InfoPositionRatio);
            const FVector2D Position = FMath::Lerp(ArmorFocusStartRatio * Size, GoalRatio * Size,
                EvaluateScanProgress(ArmorFocusMoveCurve, Time, true));
            InfoPositionRatio = Position / Size;
            SetInfoPanelPosition(Position);
        }
        if (ArmorFocusElapsed < FMath::Max(0.0f, MoveDuration)) return;
        ArmorFocusPhase = EArmorFocusPhase::Visible;
        ArmorFocusElapsed = 0.0f;
    }
    else if (ArmorFocusElapsed >= FMath::Max(0.0f, ArmorFocusBlinkDuration)
        + GetArmorFocusHoldDuration())
    {
        ReturnArmorFocus();
    }
}

float UTerTargetInfoWidget::GetArmorFocusHoldDuration() const
{
    const FTerTargetInfoScanSequence* Sequence = GetScanSequence();
    return FMath::Max(0.0f, Sequence ? Sequence->ArmorFocusHoldDuration : ArmorFocusHoldDuration);
}

float UTerTargetInfoWidget::GetArmorFocusOpacity() const
{
    if (ArmorFocusPhase == EArmorFocusPhase::MovingOut) return 0.0f;
    return ArmorFocusBlinkDuration > 0.0f && ArmorFocusElapsed < ArmorFocusBlinkDuration
        ? UTerUIEffectLibrary::GetToggleBlink(ArmorFocusElapsed / ArmorFocusBlinkDuration, 3) : 1.0f;
}

void UTerTargetInfoWidget::ResetArmorDocking()
{
    ArmorFocusPhase = EArmorFocusPhase::None;
    if (UTerArmorInfoWidget* Armor = Cast<UTerArmorInfoWidget>(this))
    {
        Armor->SetCompactLayout(false);
    }
    ArmorDockPhase = EArmorDockPhase::Leader;
    bArmorDockedOnce = false;
    ArmorLeaderElapsed = 0.0f;
    ArmorPlacementRetryElapsed = 0.0f;
    ArmorDockElapsed = 0.0f;
    ArmorDockOrder = INDEX_NONE;
    ArmorDockStartRatio = FVector2D::ZeroVector;
    ArmorDockLeaderAlpha = 0.0f;
}

void UTerTargetInfoWidget::SkipArmorEntryToDock(const FGeometry& Geometry)
{
    UTerTargetInfoWidget* Parent = ParentHUD.Get();
    UTerArmorInfoWidget* Armor = Cast<UTerArmorInfoWidget>(this);
    if (!Parent || !Armor || !InfoPanel) return;
    // 코너스캔·리드라인·문자 복원 없이 완성된 합류 행 상태로 바로 놓는다.
    Armor->SetCompactLayout(true);
    if (const FTerTargetInfoScanSequence* Sequence = GetScanSequence())
    {
        ScanElapsed = Sequence->GetEntranceEndTime();
    }
    MarkerPhase = ETerTargetMarkerPhase::Settled;
    InfoRevealPhase = EInfoRevealPhase::Complete;
    bTextRevealStarted = true;
    TextRevealElapsed = GetGlyphAnimationEndTime(false);
    for (const FTerTargetTextLine& Line : TextLines)
    {
        if (Line.Widget && !Line.bMarkerText)
        {
            TextRevealElapsed = FMath::Max(TextRevealElapsed,
                GetTextRowDelay(Line) + GetGlyphAnimationEndTime(false));
        }
    }
    if (ArmorDockOrder == INDEX_NONE) ArmorDockOrder = Parent->NextArmorDockOrder++;
    ArmorDockPhase = EArmorDockPhase::Docked;
    bArmorDockedOnce = true;
    const FVector2D HUDSize = Geometry.GetLocalSize();
    if (HUDSize.X > 0.0 && HUDSize.Y > 0.0)
    {
        const FVector2D Goal = Parent->GetArmorDockGoal(this, Geometry);
        InfoPositionRatio = Goal / HUDSize;
        ArmorDockStartRatio = InfoPositionRatio;
        bHasInfoPosition = true;
        SetInfoPanelPosition(Goal);
    }
    LeaderAlpha = 0.0f;
    InfoLineProgress = 1.0f;
}

float UTerTargetInfoWidget::GetArmorDockProgress() const
{
    const float MoveDuration = GetScanSequence() ? FMath::Max(0.05f, ArmorDockMoveDuration) : ArmorDockMoveDuration;
    const float Time = MoveDuration > 0.0f ? ArmorDockElapsed / MoveDuration : 1.0f;
    return EvaluateScanProgress(ArmorDockMoveCurve, Time, true);
}

void UTerTargetInfoWidget::UpdateArmorDocking(const FGeometry& Geometry, float DeltaTime)
{
    UTerTargetInfoWidget* Parent = ParentHUD.Get();
    const FTerTargetInfoScanSequence* Sequence = GetScanSequence();
    if (!Parent || (!Sequence && ArmorEndMode != ETerArmorInfoEndMode::DockBelowHealth && !bInfoFallback)
        || ArmorDockPhase != EArmorDockPhase::Leader || !InfoPanel
        || ArmorFocusPhase != EArmorFocusPhase::None) return;
    if (Sequence && bInfoFallback)
    {
        if (!IsLeaderReady()) return;

        // 다른 패널이 보간 중이거나 타원이 바뀌면 잠깐 막혔던 자리가 다시 열릴 수 있다.
        ArmorPlacementRetryElapsed += FMath::Max(0.0f, DeltaTime);
        if (ArmorPlacementRetryElapsed < FMath::Max(0.01f, Sequence->ArmorReorderInterval)) return;
    }
    else
    {
        ArmorPlacementRetryElapsed = 0.0f;
    }
    const bool bHidden = !ScreenBounds.bIsValid || !InfoPanel->IsVisible();
    const float HoldDuration = FMath::Max(0.0f, Sequence ? Sequence->ArmorLeaderHold : ArmorLeaderHoldDuration);
    if (Sequence && !bInfoFallback)
    {
        if (!bArmorLeaderDrawn) return;
        ArmorLeaderElapsed += FMath::Max(0.0f, DeltaTime);
        if (ArmorLeaderElapsed < HoldDuration) return;
    }
    if (!Sequence && !bInfoFallback && ArmorLeaderElapsed < HoldDuration)
    {
        // 박스 부착 분리는 Hold 뒤 축소 시작에 일어나므로 여기서는 대기하지 않는다.
        // 보스는 중복 HP를 숨기고 별도 패널을 쓰므로 실제 HP 표시 경로로 준비 여부를 판정한다.
        const bool bHealthVisible = Parent->InfoPanel
            && (Parent->InfoPanel->IsVisible() || Parent->UsesBossHealthPanel());
        const bool bVisibleReady = bHealthVisible
            && !Parent->IsInfoAttached() && LeaderAlpha >= 0.99f
            && bTextRevealStarted && InfoRevealPhase == EInfoRevealPhase::Complete;
        if (!bHidden && !bVisibleReady) return;
        ArmorLeaderElapsed += FMath::Max(0.0f, DeltaTime);
        if (ArmorLeaderElapsed < HoldDuration) return;
    }
    if (Sequence && Parent->UsesCombinedArmor() && !bHidden && !bInfoFallback
        && (InfoRevealPhase != EInfoRevealPhase::Complete || !bTextRevealStarted
            || TextLines.ContainsByPredicate([](const FTerTargetTextLine& Line)
            {
                return Line.Widget && !Line.bMarkerText && (!Line.bFinalTextApplied || !Line.bGlyphAnimationComplete);
            })))
    {
        return;
    }
    // 보이는 항목은 코너스캔 중앙 축소가 끝난 뒤 합류를 시작한다.
    if (!Sequence && !bInfoFallback && !bHidden && MarkerPhase != ETerTargetMarkerPhase::Settled) return;
    const FVector2D HUDSize = Geometry.GetLocalSize();
    if (HUDSize.X <= 0.0 || HUDSize.Y <= 0.0) return;
    UTerArmorInfoWidget* Armor = Cast<UTerArmorInfoWidget>(this);
    if (!Armor || (!Armor->SetCompactLayout(true) && !Sequence)) return;
    if (ArmorDockOrder == INDEX_NONE) ArmorDockOrder = Parent->NextArmorDockOrder++;
    // 한 번도 배치되지 않은 패널은 화면 원점에서 날아오지 않고 최종 합류 위치에서 나타난다.
    ArmorDockStartRatio = bHasInfoPosition ? InfoPositionRatio
        : Parent->GetArmorDockGoal(this, Geometry) / HUDSize;
    ArmorDockLeaderAlpha = LeaderAlpha;
    ArmorDockPhase = EArmorDockPhase::Moving;
    if (Sequence && bInfoFallback && InfoRevealPhase == EInfoRevealPhase::Waiting)
    {
        InfoRevealPhase = EInfoRevealPhase::Info;
        InfoRevealElapsed = 0.0f;
    }
    else if (bHidden && !Sequence)
    {
        InfoRevealPhase = EInfoRevealPhase::Complete;
    }
    ArmorDockElapsed = 0.0f;
    InfoLineProgress = 0.0f;
    UpdateArmorDockPlacement(Geometry, 0.0f);
}

void UTerTargetInfoWidget::ResetArmorSelectionIndicator()
{
    SelectedArmorRow.Reset();
    ArmorSelectionMoveElapsed = 0.0f;
    ArmorSelectionBlinkElapsed = 0.0f;
    if (ArmorSelectionIndicator) ArmorSelectionIndicator->SetVisibility(ESlateVisibility::Hidden);
}

void UTerTargetInfoWidget::UpdateArmorSelectionIndicator(const FGeometry& Geometry, float DeltaTime)
{
    if (!ArmorSelectionIndicator) return;
    const UTerTargetInfoViewModel* Target = GetLockOnTarget();
    UTerTargetInfoWidget* Selected = nullptr;
    if (Target && !Target->SelectedArmorEntryId.IsNone())
    {
        for (UTerTargetInfoWidget* Armor : ArmorWidgets)
        {
            if (!IsValid(Armor) || Armor->ArmorDockPhase != EArmorDockPhase::Docked
                || !Armor->InfoPanel || !Armor->InfoPanel->IsVisible()
                || !Target->ArmorViewModels.IsValidIndex(Armor->ArmorIndex)) continue;
            const UTerArmorInfoViewModel* Model = Target->ArmorViewModels[Armor->ArmorIndex];
            if (Model && !Model->bDepleted && Model->EntryId == Target->SelectedArmorEntryId)
            {
                Selected = Armor;
                break;
            }
        }
    }
    if (!Selected)
    {
        ResetArmorSelectionIndicator();
        return;
    }
    FVector2D Goal = Selected->GetInfoPanelPosition(Geometry);
    // 행의 높이를 따라가되 가로 기준은 HP 패널의 왼쪽 라인을 공유한다.
    Goal.X = GetInfoPanelPosition(Geometry).X;
    Goal += ArmorSelectionOffset;
    if (SelectedArmorRow.Get() != Selected)
    {
        // 최초 표시만 점멸하고, 다른 행 선택은 현재 이동 중 위치에서 이어서 보간한다.
        if (!SelectedArmorRow.IsValid())
        {
            ArmorSelectionPosition = Goal;
            ArmorSelectionBlinkElapsed = 0.0f;
        }
        ArmorSelectionStart = ArmorSelectionPosition;
        ArmorSelectionMoveElapsed = 0.0f;
        SelectedArmorRow = Selected;
    }
    const float Seconds = FMath::Max(0.0f, DeltaTime);
    ArmorSelectionMoveElapsed += Seconds;
    ArmorSelectionBlinkElapsed += Seconds;
    const float MoveTime = ArmorSelectionMoveDuration > 0.0f
        ? ArmorSelectionMoveElapsed / ArmorSelectionMoveDuration : 1.0f;
    ArmorSelectionPosition = FMath::Lerp(ArmorSelectionStart, Goal,
        EvaluateScanProgress(ArmorSelectionMoveCurve, MoveTime, true));
    const float BlinkTime = ArmorSelectionBlinkDuration > 0.0f
        ? ArmorSelectionBlinkElapsed / ArmorSelectionBlinkDuration : 1.0f;
    const float Alpha = BlinkTime >= 1.0f ? 1.0f
        : UTerUIEffectLibrary::GetToggleBlink(BlinkTime, 3);
    if (ArmorSelectionIndicator->GetRenderOpacity() != Alpha)
    {
        ArmorSelectionIndicator->SetRenderOpacity(Alpha);
    }
    const float BaseHeight = ArmorSelectionIndicator->GetDesiredSize().Y;
    const FVector2D Scale(1.0f, BaseHeight > 0.0f
        ? Selected->InfoPanel->GetDesiredSize().Y / BaseHeight : 1.0f);
    if (!ArmorSelectionIndicator->GetRenderTransform().Translation.Equals(ArmorSelectionPosition))
    {
        ArmorSelectionIndicator->SetRenderTranslation(ArmorSelectionPosition);
    }
    if (!ArmorSelectionIndicator->GetRenderTransform().Scale.Equals(Scale))
    {
        ArmorSelectionIndicator->SetRenderScale(Scale);
    }
    ArmorSelectionIndicator->SetVisibility(ESlateVisibility::HitTestInvisible);
}

bool UTerTargetInfoWidget::UpdateArmorDockPlacement(const FGeometry& Geometry, float DeltaTime)
{
    if (ArmorDockPhase == EArmorDockPhase::Leader) return false;
    UTerTargetInfoWidget* Parent = ParentHUD.Get();
    if (!Parent || !Parent->InfoPanel) return true;
    const FVector2D HUDSize = Geometry.GetLocalSize();
    if (HUDSize.X <= 0.0 || HUDSize.Y <= 0.0) return true;
    ArmorDockElapsed += FMath::Max(0.0f, DeltaTime);
    const FVector2D Goal = Parent->GetArmorDockGoal(this, Geometry);
    const bool bUseSequence = GetScanSequence() != nullptr;
    const float MoveDuration = bUseSequence ? FMath::Max(0.05f, ArmorDockMoveDuration) : ArmorDockMoveDuration;
    const FVector2D Position = bUseSequence && ArmorDockPhase == EArmorDockPhase::Docked
        ? FMath::Lerp(InfoPositionRatio * HUDSize, Goal, GetInfoFollowAlpha(DeltaTime))
        : FMath::Lerp(ArmorDockStartRatio * HUDSize, Goal, GetArmorDockProgress());
    if (ArmorDockElapsed >= FMath::Max(0.0f, MoveDuration))
    {
        if (ArmorDockPhase == EArmorDockPhase::Moving && bArmorDockedOnce)
        {
            if (APawn* Pawn = GetOwningPlayerPawn())
            {
                UTerLockOnComponent* LockOn = Pawn->FindComponentByClass<UTerLockOnComponent>();
                const UTerTargetInfoViewModel* Target = GetLockOnTarget();
                if (LockOn && Target && Target->ArmorViewModels.IsValidIndex(ArmorIndex))
                {
                    if (const UTerArmorInfoViewModel* Model = Target->ArmorViewModels[ArmorIndex].Get())
                    {
                        LockOn->FinishArmorFocusHighlight(Model->EntryId);
                    }
                }
            }
        }
        ArmorDockPhase = EArmorDockPhase::Docked;
        bArmorDockedOnce = true;
    }
    InfoPositionRatio = Position / HUDSize;
    bHasInfoPosition = true;
    bInfoFallback = false;
    SetInfoPanelPosition(Position);
    const bool bCollapsedIntoSummary = ArmorDockPhase == EArmorDockPhase::Docked && Parent->UsesCombinedArmor();
    InfoPanel->SetVisibility(bCollapsedIntoSummary
        ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    if (bCollapsedIntoSummary)
    {
        for (FTerTargetTextLine& Line : TextLines)
        {
            if (!Line.Widget || Line.bMarkerText) continue;
            Line.GlyphLayout.Reset();
            Line.PaintAlpha = 0.0f;
            if (Line.Widget->GetRenderOpacity() != 0.0f)
            {
                Line.Widget->SetRenderOpacity(0.0f);
            }
        }
    }
    return true;
}

FVector2D UTerTargetInfoWidget::GetInfoPanelPosition(const FGeometry& Geometry) const
{
    if (UsesBossHealthPanel())
    {
        return GetBossHealthPanelBounds(Geometry).Min;
    }
    FVector2D Position = InfoPositionRatio * Geometry.GetLocalSize();
    if (!ParentHUD.IsValid() && HealthDockLift > 0.0f)
    {
        Position.Y = FMath::Max(0.0, Position.Y - HealthDockLift);
    }
    return Position;
}

FBox2D UTerTargetInfoWidget::GetBossHealthPanelBounds(const FGeometry& Geometry) const
{
    const FGeometry& PanelGeometry = BossHealthPanel->GetCachedGeometry();
    if (!PanelGeometry.GetLocalSize().IsNearlyZero())
    {
        // 부모가 다른 BP 패널의 원점과 하단을 같은 HUD 좌표계에서 계산한다.
        return FBox2D(
            Geometry.AbsoluteToLocal(PanelGeometry.LocalToAbsolute(FVector2D::ZeroVector)),
            Geometry.AbsoluteToLocal(PanelGeometry.LocalToAbsolute(PanelGeometry.GetLocalSize())));
    }
    const FVector2D Position = GetHealthScreenTopPosition(Geometry);
    return FBox2D(Position, Position + InfoPanel->GetDesiredSize());
}

FVector2D UTerTargetInfoWidget::GetArmorDockGoal(const UTerTargetInfoWidget* Armor,
    const FGeometry& Geometry) const
{
    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    FVector2D Position;
    if (UsesBossHealthPanel())
    {
        const FBox2D Bounds = GetBossHealthPanelBounds(Geometry);
        Position = FVector2D(Bounds.Min.X, Bounds.Max.Y);
    }
    else
    {
        Position = GetInfoPanelPosition(Geometry);
        Position.Y += InfoPanel->GetDesiredSize().Y;
    }
    Position.Y += FMath::Max(0.0f, ArmorDockPanelGap) / Scale;
    const bool bCombined = UsesCombinedArmor();
    for (const UTerTargetInfoWidget* Other : ArmorWidgets)
    {
        if (bCombined) break;
        if (!IsValid(Other) || !Other->InfoPanel || Other->ArmorDockOrder == INDEX_NONE
            || Other->ArmorDockPhase == EArmorDockPhase::Leader
            || Other->InfoPanel->GetVisibility() == ESlateVisibility::Collapsed
            || Other->ArmorDockOrder >= Armor->ArmorDockOrder) continue;
        Position.Y += Other->InfoPanel->GetDesiredSize().Y
            + FMath::Max(0.0f, ArmorDockRowGap) / Scale;
    }
    Position.X = FMath::Clamp(Position.X, 0.0, FMath::Max(0.0,
        Geometry.GetLocalSize().X - Armor->InfoPanel->GetDesiredSize().X));
    return Position;
}

void UTerTargetInfoWidget::UpdateHealthDocking(const FGeometry& Geometry, float DeltaTime)
{
    if (ParentHUD.IsValid()) return;
    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    float Goal = 0.0f;
    int32 Count = 0;
    for (const UTerTargetInfoWidget* Armor : ArmorWidgets)
    {
        if (!IsValid(Armor) || !Armor->InfoPanel
            || Armor->InfoPanel->GetVisibility() == ESlateVisibility::Collapsed
            || Armor->ArmorDockPhase == EArmorDockPhase::Leader) continue;
        Goal += Armor->InfoPanel->GetDesiredSize().Y;
        ++Count;
    }
    if (Count > 0)
    {
        Goal += (FMath::Max(0.0f, ArmorDockPanelGap) + FMath::Max(0.0f, HealthDockTopPadding)
            + FMath::Max(0.0f, ArmorDockRowGap) * (Count - 1)) / Scale;
    }
    if (!FMath::IsNearlyEqual(Goal, HealthDockLiftGoal))
    {
        // 새 행이 합류하거나 사라져도 현재 높이부터 이어서 이동한다.
        HealthDockLiftStart = HealthDockLift;
        HealthDockLiftGoal = Goal;
        HealthDockElapsed = 0.0f;
    }
    HealthDockElapsed += FMath::Max(0.0f, DeltaTime);
    const float Time = HealthDockMoveDuration > 0.0f
        ? HealthDockElapsed / HealthDockMoveDuration : 1.0f;
    HealthDockLift = FMath::Lerp(HealthDockLiftStart, HealthDockLiftGoal,
        EvaluateScanProgress(HealthDockMoveCurve, Time, true));
}

// --- 바운드 투영 / 회피 대상 수집 ---------------------------------------------------------------------------

const UTerTargetInfoProfile* UTerTargetInfoWidget::GetTargetProfile() const
{
    if (const UTerTargetInfoWidget* Parent = ParentHUD.Get())
    {
        return Parent->ActiveTargetProfile.Get();
    }
    return ActiveTargetProfile.Get();
}

void UTerTargetInfoWidget::RefreshTargetProfile()
{
    if (ParentHUD.IsValid())
    {
        return;
    }
    const UTerTargetInfoProfileComponent* Source = TargetProfileSource.Get();
    const UTerTargetInfoProfile* MonsterProfile = Source ? Source->GetLoadedProfile() : nullptr;
    const UTerTargetInfoProfile* BaseProfile = DefaultProfile.Get();
    const UTerTargetInfoProfile* ActiveProfile = MonsterProfile ? MonsterProfile : BaseProfile;
    if (ActiveTargetProfile.Get() == ActiveProfile)
    {
        return;
    }

    ActiveTargetProfile = ActiveProfile;
    const UTerTargetInfoProfile* Profile = GetTargetProfile();
    ProfileMesh.Reset();
    ProfileAreaBones.Reset();
    ProfileHealthBone = NAME_None;
    const UTerTargetInfoViewModel* Target = GetLockOnTarget();
    if (!Profile || !Target)
    {
        return;
    }

    USkeletalMeshComponent* Mesh = nullptr;
    if (!Profile->MeshComponentName.IsNone())
    {
        if (AActor* Actor = Target->GetTargetActor())
        {
            TInlineComponentArray<USkeletalMeshComponent*> Meshes(Actor);
            for (USkeletalMeshComponent* Candidate : Meshes)
            {
                if (Candidate && Candidate->GetFName() == Profile->MeshComponentName)
                {
                    Mesh = Candidate;
                    break;
                }
            }
        }
    }
    else
    {
        for (const TWeakObjectPtr<UMeshComponent>& Tracked : Target->GetTrackedMeshes())
        {
            USkeletalMeshComponent* Candidate = Cast<USkeletalMeshComponent>(Tracked.Get());
            if (!Candidate)
            {
                continue;
            }
            for (FName Anchor : Profile->AreaBonesOrSockets)
            {
                if (!Anchor.IsNone() && Candidate->DoesSocketExist(Anchor))
                {
                    Mesh = Candidate;
                    break;
                }
            }
            if (Mesh || (!Profile->HealthBoneOrSocket.IsNone()
                && Candidate->DoesSocketExist(Profile->HealthBoneOrSocket)))
            {
                Mesh = Candidate;
                break;
            }
        }
    }

    if (!Mesh)
    {
        return;
    }
    ProfileMesh = Mesh;
    for (FName Anchor : Profile->AreaBonesOrSockets)
    {
        if (!Anchor.IsNone() && Mesh->DoesSocketExist(Anchor))
        {
            ProfileAreaBones.AddUnique(Anchor);
        }
    }
    if (!Profile->HealthBoneOrSocket.IsNone() && Mesh->DoesSocketExist(Profile->HealthBoneOrSocket))
    {
        ProfileHealthBone = Profile->HealthBoneOrSocket;
    }
}

FBox2D UTerTargetInfoWidget::ProjectProfileArea(const FGeometry& Geometry) const
{
    FBox2D Bounds(ForceInit);
    const UTerTargetInfoProfile* Profile = GetTargetProfile();
    const USkeletalMeshComponent* Mesh = ProfileMesh.Get();
    APlayerController* Player = GetOwningPlayer();
    if (!Profile || !Mesh || !Player || ProfileAreaBones.IsEmpty())
    {
        return Bounds;
    }
    const FVector2D Viewport = UWidgetLayoutLibrary::GetViewportSize(this);
    if (Viewport.X <= 0.0 || Viewport.Y <= 0.0)
    {
        return Bounds;
    }
    const FVector2D PixelToLocal = Geometry.GetLocalSize() / Viewport;
    for (FName Anchor : ProfileAreaBones)
    {
        FVector2D Pixels;
        if (!Player->ProjectWorldLocationToScreen(Mesh->GetSocketLocation(Anchor), Pixels, false))
        {
            return FBox2D(ForceInit);
        }
        Bounds += Pixels * PixelToLocal;
    }
    const FVector2D Size = Bounds.GetSize();
    const FVector2D MinSize = Profile->MinimumAreaSize / FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const FVector2D Extent(FMath::Max3(1.0, Size.X, MinSize.X) * 0.5,
        FMath::Max3(1.0, Size.Y, MinSize.Y) * 0.5);
    return FBox2D(Bounds.GetCenter() - Extent, Bounds.GetCenter() + Extent);
}

bool UTerTargetInfoWidget::ProjectProfileHealthAnchor(const FGeometry& Geometry, FVector2D& OutPosition) const
{
    const USkeletalMeshComponent* Mesh = ProfileMesh.Get();
    APlayerController* Player = GetOwningPlayer();
    if (!Mesh || !Player || ProfileHealthBone.IsNone())
    {
        return false;
    }
    const FVector2D Viewport = UWidgetLayoutLibrary::GetViewportSize(this);
    FVector2D Pixels;
    if (Viewport.X <= 0.0 || Viewport.Y <= 0.0
        || !Player->ProjectWorldLocationToScreen(Mesh->GetSocketLocation(ProfileHealthBone), Pixels, false))
    {
        return false;
    }
    OutPosition = Pixels * (Geometry.GetLocalSize() / Viewport);
    return true;
}

FBox2D UTerTargetInfoWidget::ProjectWorldBounds(const FBox& Bounds,
    const FGeometry& Geometry, bool bAllowPartial) const
{
    if (const UTerTargetInfoWidget* Parent = ParentHUD.Get())
    {
        return Parent->ProjectWorldBounds(Bounds, Geometry, bAllowPartial);
    }
    APlayerController* Player = GetOwningPlayer();
    if (!Player || !Bounds.IsValid) return FBox2D(ForceInit);
    if (BoundsProjectionFrame != GFrameCounter || BoundsProjectionPlayer != Player
        || BoundsProjectionGeometry != Geometry)
    {
        for (auto& Cache : BoundsProjectionCache) Cache.Reset();
        BoundsProjectionFrame = GFrameCounter;
        BoundsProjectionPlayer = Player;
        BoundsProjectionGeometry = Geometry;
        BoundsViewportSize = UWidgetLayoutLibrary::GetViewportSize(this);
    }
    TMap<FBox, FBox2D>& Cache = BoundsProjectionCache[bAllowPartial ? 1 : 0];
    if (const FBox2D* Cached = Cache.Find(Bounds))
    {
        return *Cached;
    }
    FBox2D Projected(ForceInit);
    if (BoundsViewportSize.X <= 0.0 || BoundsViewportSize.Y <= 0.0) return Projected;
    // HUD는 뷰포트 전체를 채운다. RetainerBox 안팎의 절대좌표계가 달라 픽셀 비율로 로컬에 직접 매핑한다.
    // shortcut: 화면 분할 미지원(전체 뷰포트 기준), 분할 화면 도입 시 플레이어 영역 크기로 교체.
    const FVector2D PixelToLocal = Geometry.GetLocalSize() / BoundsViewportSize;
    for (int32 Corner = 0; Corner < 8; ++Corner)
    {
        const FVector Point(
            (Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
            (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y,
            (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
        FVector2D Pixels;
        if (!Player->ProjectWorldLocationToScreen(Point, Pixels, false))
        {
            if (!bAllowPartial)
            {
                Projected.Init();
                break;
            }
            continue;
        }
        Projected += Pixels * PixelToLocal;
    }
    Cache.Add(Bounds, Projected);
    return Projected;
}

FBox UTerTargetInfoWidget::GetVisibleActorBounds(AActor* Actor)
{
    FActorMeshCache* Cache = &AvoidanceMeshCaches.FindOrAdd(Actor);
    const TSet<UActorComponent*>& Components = Actor->GetComponents();
    bool bTopologyChanged = Cache->Components.Num() != Components.Num();
    if (!bTopologyChanged)
    {
        for (const TWeakObjectPtr<UActorComponent>& Component : Cache->Components)
        {
            if (!Component.IsValid() || !Components.Contains(Component.Get()))
            {
                bTopologyChanged = true;
                break;
            }
        }
    }
    if (bTopologyChanged)
    {
        Cache->Components.Reset(Components.Num());
        Cache->Meshes.Reset();
        for (UActorComponent* Component : Components)
        {
            Cache->Components.Add(Component);
            if (UMeshComponent* Mesh = Cast<UMeshComponent>(Component)) Cache->Meshes.Add(Mesh);
        }
    }
    FBox Bounds(ForceInit);
    for (const TWeakObjectPtr<UMeshComponent>& Entry : Cache->Meshes)
    {
        UMeshComponent* Mesh = Entry.Get();
        if (Mesh && Mesh->IsRegistered() && Mesh->IsVisible()
            && !Mesh->bOwnerNoSee && !Mesh->bHiddenInGame)
        {
            Bounds += Mesh->Bounds.GetBox();
        }
    }
    return Bounds;
}

void UTerTargetInfoWidget::UpdateScreenBounds(const FGeometry& Geometry)
{
    ScreenBounds.Init();
    ArmorReferenceScreenBounds.Reset();
    ProfileHealthScreenLocation.Reset();
    TargetWorldBounds.Init();
    PlayerScreenBounds.Init();
    ExtraAvoidanceBounds.Reset();
    ExtraActorAvoidanceBounds.Reset();
    AvoidanceActors.RemoveAll([](const auto& Actor) { return !Actor.IsValid(); });
    AvoidanceWidgets.RemoveAll([](const auto& Widget) { return !Widget.IsValid(); });
    UTerTargetInfoViewModel* Target = GetLockOnTarget();
    APlayerController* Player = GetOwningPlayer();
    if (!Target || !Player || Geometry.GetLocalSize().IsNearlyZero()) return;

    FVector WorldMin;
    FVector WorldMax;
    const bool bValidBounds = ArmorIndex == INDEX_NONE
        ? Target->GetWorldBounds(WorldMin, WorldMax)
        : Target->ArmorViewModels.IsValidIndex(ArmorIndex)
            && Target->ArmorViewModels[ArmorIndex]->GetWorldBounds(WorldMin, WorldMax);
    const FBox WorldBounds = bValidBounds ? FBox(WorldMin, WorldMax) : FBox(ForceInit);
    TargetWorldBounds = WorldBounds;

    ScreenBounds = ArmorIndex == INDEX_NONE ? ProjectProfileArea(Geometry) : FBox2D(ForceInit);
    const bool bUsesProfileArea = ScreenBounds.bIsValid;
    if (!ScreenBounds.bIsValid && bValidBounds)
    {
        ScreenBounds = ProjectWorldBounds(WorldBounds, Geometry, false);
    }
    if (const FTerTargetInfoScanSequence* Sequence = GetScanSequence(); Sequence && ScreenBounds.bIsValid)
    {
        const FVector2D Center = ScreenBounds.GetCenter();
        const FVector2D Extent = ScreenBounds.GetExtent() * FMath::Max(0.01f, Sequence->AreaScale);
        ScreenBounds = FBox2D(Center - Extent, Center + Extent);
    }
    if (bUsesProfileArea && !Target->ArmorViewModels.IsEmpty())
    {
        // 프로필은 전체 마커만 바꾼다. 장갑 배치에는 기존 몬스터 렌더 바운드를 사용한다.
        ArmorReferenceScreenBounds = ProjectWorldBounds(WorldBounds, Geometry, false);
    }
    if (!bValidBounds && !ScreenBounds.bIsValid) return;
    if (ArmorIndex == INDEX_NONE && GetEffectiveHealthBarPlacement() == ETerTargetHealthPlacement::AboveTarget)
    {
        FVector2D HealthAnchor;
        if (ProjectProfileHealthAnchor(Geometry, HealthAnchor))
        {
            ProfileHealthScreenLocation = HealthAnchor;
        }
    }

    if (UTerTargetInfoWidget* Parent = ParentHUD.Get())
    {
        const UTerTargetInfoProfile* Profile = GetTargetProfile();
        if (!Profile || Profile->bConstrainArmorMarkersToBody)
        {
            const FBox2D& ArmorBounds = Parent->ArmorReferenceScreenBounds.Get(Parent->ScreenBounds);
            // 아머 마커의 선 두께와 여백까지 몸체 영역 안에 들어오도록 제한한다.
            const double MarkerMargin = (GetLineThickness() + 2.0f)
                / FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
            const FVector2D Min(
                FMath::Max(ScreenBounds.Min.X, ArmorBounds.Min.X + MarkerMargin),
                FMath::Max(ScreenBounds.Min.Y, ArmorBounds.Min.Y + MarkerMargin));
            const FVector2D Max(
                FMath::Min(ScreenBounds.Max.X, ArmorBounds.Max.X - MarkerMargin),
                FMath::Min(ScreenBounds.Max.Y, ArmorBounds.Max.Y - MarkerMargin));
            if (ScreenBounds.bIsValid && ArmorBounds.bIsValid
                && Min.X < Max.X && Min.Y < Max.Y)
            {
                ScreenBounds = FBox2D(Min, Max);
            }
            else
            {
                ScreenBounds.Init();
            }
        }
        // 파츠 코너스캔(실제로 그려지는 ㄱ자 브래킷)의 중심을 지정 본(HUD 리드라인 소켓)의 화면 위치에 맞춘다.
        // 리드라인도 같은 본에서 출발하므로 코너스캔 중심과 리드라인 시작점이 일치한다.
        const UTerArmorInfoViewModel* ArmorModel = Target->ArmorViewModels.IsValidIndex(ArmorIndex)
            ? Target->ArmorViewModels[ArmorIndex].Get() : nullptr;
        const FVector2D Viewport = UWidgetLayoutLibrary::GetViewportSize(this);
        FVector BoneLocation;
        FVector2D BonePixels;
        if (ScreenBounds.bIsValid && ArmorModel && Viewport.GetMin() > 0.0
            && ArmorModel->TryGetLeaderWorldLocation(BoneLocation)
            && Player->ProjectWorldLocationToScreen(BoneLocation, BonePixels, false))
        {
            const FVector2D Bone = BonePixels * (Geometry.GetLocalSize() / Viewport);
            const FVector2D Offset = Bone - GetLeaderStartBounds(Geometry.Scale).GetCenter();
            ScreenBounds = FBox2D(ScreenBounds.Min + Offset, ScreenBounds.Max + Offset);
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
    // Pawn 교체·대상 해제 시 이전 메시 참조와 배열을 남기지 않는다.
    if (BoundsCachedPawn != Player->GetPawn())
    {
        if (!AvoidanceActors.Contains(BoundsCachedPawn)) AvoidanceMeshCaches.Remove(BoundsCachedPawn);
        BoundsCachedPawn = Player->GetPawn();
    }
    for (auto Entry = AvoidanceMeshCaches.CreateIterator(); Entry; ++Entry)
    {
        if (!Entry.Key().IsValid()) Entry.RemoveCurrent();
    }
    // 로컬 Pawn의 가시 메시를 회피하며 캡슐과 이펙트는 제외한다.
    if (APawn* Pawn = Player->GetPawn(); Pawn && !Pawn->IsHidden())
    {
        PlayerScreenBounds = ProjectWorldBounds(GetVisibleActorBounds(Pawn), Geometry, true);
    }
}

void UTerTargetInfoWidget::UpdateExtraAvoidanceBounds(const FGeometry& Geometry)
{
    APlayerController* Player = GetOwningPlayer();
    UTerTargetInfoViewModel* Target = GetLockOnTarget();
    for (const TWeakObjectPtr<AActor>& Entry : AvoidanceActors)
    {
        AActor* Actor = Entry.Get();
        if (!Actor || Actor->IsHidden() || Actor->GetWorld() != GetWorld()
            || Actor == Target->GetTargetActor() || Actor == Player->GetPawn())
        {
            continue;
        }
        const FBox2D Bounds = ProjectWorldBounds(GetVisibleActorBounds(Actor), Geometry, true);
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

double UTerTargetInfoWidget::GetInfoFollowAlpha(float DeltaTime) const
{
    return 1.0 - FMath::Exp(-FMath::Max(0.1f, InfoFollowSpeed) * FMath::Max(0.0f, DeltaTime));
}

void UTerTargetInfoWidget::UpdateHealthAutoPlacement(const FGeometry& Geometry, float DeltaTime)
{
    if (ParentHUD.IsValid() || InfoKind != ETerTargetInfoKind::WholeTarget) return;
    const ETerTargetHealthPlacement Placement = GetEffectiveHealthBarPlacement();
    const UTerTargetInfoViewModel* Target = GetLockOnTarget();
    const UTerTargetInfoProfile* Profile = GetTargetProfile();
    if ((!Profile || Profile->HealthMode == ETerTargetInfoHealthMode::Inherit)
        && Target && (Target->TargetRankTag == TerCombatGameplayTags::Character_Type_Enemy_Elite
        || Target->TargetRankTag == TerCombatGameplayTags::Character_Type_Enemy_Normal))
    {
        bHealthAtScreenTop = false;
        return;
    }
    const FVector2D ViewportSize = Geometry.GetLocalSize();
    const bool bWasAtScreenTop = bHealthAtScreenTop;
    if (bWasAtScreenTop && HealthTopHoldElapsed >= 0.0f)
    {
        HealthTopHoldElapsed = FMath::Min(2.0f,
            HealthTopHoldElapsed + FMath::Max(0.0f, DeltaTime));
    }
    bHealthAtScreenTop = false;
    if (ScreenBounds.bIsValid
        && (Placement != ETerTargetHealthPlacement::ScreenTopCenter || IsInfoAttached()))
    {
        const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
        const FTerTargetInfoPresentation& Settings = GetPresentation();
        const bool bAttached = MarkerPhase < ETerTargetMarkerPhase::Shrink
            && (Settings.DisplayMode == ETerTargetInfoDisplayMode::MarkerBox
                || (Settings.LeaderStart == ETerTargetLeaderStartMode::AttachedThenDetach
                    && !bInfoDetached && !IsLeaderReady()));
        double PanelTop = ScreenBounds.Min.Y - InfoPanel->GetDesiredSize().Y;
        if (bAttached)
        {
            PanelTop = ScreenBounds.GetCenter().Y
                + (ScreenBounds.Min.Y - ScreenBounds.GetCenter().Y) * MarkerExpansion
                - InfoPanel->GetDesiredSize().Y
                - FMath::Max(0.0f, Settings.AttachedBorderPadding) / Scale;
        }
        else if (Placement == ETerTargetHealthPlacement::AboveTarget)
        {
            if (ProfileHealthScreenLocation.IsSet())
            {
                PanelTop = FMath::Min(ScreenBounds.Min.Y, ProfileHealthScreenLocation->Y)
                    - InfoPanel->GetDesiredSize().Y;
            }
            PanelTop -= FMath::Max(0.0f, HealthBarHeadGap) / Scale;
        }
        else
        {
            PanelTop -= ScreenBounds.GetSize().Y * 0.5
                * (FMath::Max(1.0f, DelayedAvoidanceRatio) - 1.0f)
                + FMath::Max(0.0f, InfoGap) / Scale;
        }
        const FVector2D PanelSize = InfoPanel->GetDesiredSize();
        double PanelLeft = ScreenBounds.GetCenter().X - PanelSize.X * 0.5;
        if (bAttached)
        {
            PanelLeft = ScreenBounds.GetCenter().X
                + (ScreenBounds.Min.X - ScreenBounds.GetCenter().X) * MarkerExpansion
                + FMath::Max(0.0f, Settings.AttachedBorderPadding) / Scale;
        }
        else if (Placement == ETerTargetHealthPlacement::LeaderLine)
        {
            const double Right = ScreenBounds.Max.X + FMath::Max(0.0f, InfoGap) / Scale;
            PanelLeft = Right + PanelSize.X <= ViewportSize.X ? Right
                : ScreenBounds.Min.X - FMath::Max(0.0f, InfoGap) / Scale - PanelSize.X;
        }
        else if (Placement == ETerTargetHealthPlacement::AboveTarget && ProfileHealthScreenLocation.IsSet())
        {
            PanelLeft = ScreenBounds.GetCenter().X - PanelSize.X * 0.5;
        }
        // 임시 고정 좌표가 아닌 기본 배치의 패널 전체로 판정해 원래 위치로 복귀할 수 있게 한다.
        const FVector2D SafeMin(ViewportSize.X * FMath::Clamp(HealthSafeAreaInsets.Left, 0.0f, 0.45f),
            ViewportSize.Y * FMath::Clamp(HealthSafeAreaInsets.Top, 0.0f, 0.45f));
        const FVector2D SafeMax(
            ViewportSize.X * (1.0f - FMath::Clamp(HealthSafeAreaInsets.Right, 0.0f, 0.45f)),
            ViewportSize.Y * (1.0f - FMath::Clamp(HealthSafeAreaInsets.Bottom, 0.0f, 0.45f)));
        PanelTop -= HealthDockLift;
        bHealthAtScreenTop = PanelLeft < SafeMin.X - UE_KINDA_SMALL_NUMBER
            || PanelLeft + PanelSize.X > SafeMax.X + UE_KINDA_SMALL_NUMBER
            || PanelTop < SafeMin.Y - UE_KINDA_SMALL_NUMBER
            || PanelTop + PanelSize.Y > SafeMax.Y + UE_KINDA_SMALL_NUMBER
            || ScreenBounds.Min.X < -UE_KINDA_SMALL_NUMBER
            || ScreenBounds.Min.Y < -UE_KINDA_SMALL_NUMBER
            || ScreenBounds.Max.X > ViewportSize.X + UE_KINDA_SMALL_NUMBER
            || ScreenBounds.Max.Y > ViewportSize.Y + UE_KINDA_SMALL_NUMBER;
    }
    else if (!ScreenBounds.bIsValid)
    {
        // 카메라 뒤로 걸쳐 투영에 실패한 경우에도 부착 배치 대신 기존 중앙 상단으로 이동한다.
        bHealthAtScreenTop = true;
    }
    // 이동 중에 타겟이 내려와도 목적지까지 이동하고, 도착한 뒤 2초를 채워야 복귀한다.
    if (bWasAtScreenTop && HealthTopHoldElapsed < 2.0f) bHealthAtScreenTop = true;
    if (bWasAtScreenTop && !bHealthAtScreenTop)
    {
        bHealthReturning = true;
        HealthTopHoldElapsed = -1.0f;
    }
    if (!bWasAtScreenTop && bHealthAtScreenTop) HealthTopHoldElapsed = -1.0f;
    if (bHealthAtScreenTop) bHealthReturning = false;
}

FVector2D UTerTargetInfoWidget::GetHealthScreenTopPosition(const FGeometry& Geometry) const
{
    const FVector2D HUDSize = Geometry.GetLocalSize();
    const FVector2D Size = InfoPanel->GetDesiredSize();
    return FVector2D(FMath::Clamp((HUDSize.X - Size.X) * 0.5, 0.0,
        FMath::Max(0.0, HUDSize.X - Size.X)), FMath::Clamp(
        double(FMath::Max(0.0f, HealthBarTopMargin) / FMath::Max(Geometry.Scale, UE_SMALL_NUMBER)),
        0.0, FMath::Max(0.0, HUDSize.Y - Size.Y)));
}

void UTerTargetInfoWidget::UpdateFixedInfoPlacement(const FGeometry& Geometry, float DeltaTime)
{
    const FVector2D HUDSize = Geometry.GetLocalSize();
    const FVector2D Size = InfoPanel->GetDesiredSize();
    if (HUDSize.IsNearlyZero() || Size.IsNearlyZero()) return;
    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    FVector2D Position = GetHealthScreenTopPosition(Geometry);
    if (!bHealthAtScreenTop && GetEffectiveHealthBarPlacement() == ETerTargetHealthPlacement::AboveTarget)
    {
        if (!ScreenBounds.bIsValid || ScreenBounds.Max.X <= 0.0
            || ScreenBounds.Min.X >= HUDSize.X || ScreenBounds.Max.Y <= 0.0
            || ScreenBounds.Min.Y >= HUDSize.Y) return;
        const FVector2D HealthAnchor(ScreenBounds.GetCenter().X,
            ProfileHealthScreenLocation.IsSet() ? FMath::Min(ScreenBounds.Min.Y, ProfileHealthScreenLocation->Y)
                : ScreenBounds.Min.Y);
        Position = HealthAnchor - FVector2D(Size.X * 0.5, Size.Y + FMath::Max(0.0f, HealthBarHeadGap) / Scale);
    }
    Position.X = FMath::Clamp(Position.X, 0.0, FMath::Max(0.0, HUDSize.X - Size.X));
    Position.Y = FMath::Clamp(Position.Y, 0.0, FMath::Max(0.0, HUDSize.Y - Size.Y));
    const FVector2D Goal = Position;
    if (bHasInfoPosition)
    {
        const double Alpha = GetInfoFollowAlpha(DeltaTime);
        Position = FMath::Lerp(InfoPositionRatio * HUDSize, Position, Alpha);
    }
    InfoPositionRatio = Position / HUDSize;
    const bool bArrived = Position.Equals(Goal, 0.5);
    if (bArrived) bHealthReturning = false;
    if (bHealthAtScreenTop && HealthTopHoldElapsed < 0.0f && bArrived)
    {
        HealthTopHoldElapsed = 0.0f;
    }
    bHasInfoPosition = true;
    SetInfoPanelPosition(Position);
    InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UTerTargetInfoWidget::UpdateInfoPlacement(const FGeometry& Geometry, float DeltaTime)
{
    bInfoFallback = false;
    if (!InfoPanel) return;
    InfoPanel->SetVisibility(ESlateVisibility::Hidden);
    if (!ParentHUD.IsValid() && NormalArmorLayout)
    {
        const FTerTargetInfoScanSequence* Sequence = GetScanSequence();
        bCombinedArmorRevealed = bCombinedArmorRevealed || (bArmorWidgetsCreated
            && !ArmorWidgets.ContainsByPredicate([](const UTerTargetInfoWidget* Widget)
            {
                if (!IsValid(Widget) || Widget->bArmorDockedOnce) return false;
                const UTerArmorInfoWidget* Armor = Cast<UTerArmorInfoWidget>(Widget);
                return !Armor || !Armor->IsSignalLossCollapsed();
            }));
        UTerUIEffectLibrary::ApplyOpacity(NormalArmorLayout,
            !Sequence || !Sequence->bArmorAnimationEnabled || bCombinedArmorRevealed ? 1.0f : 0.0f);
    }
    if (UsesBossHealthPanel()) return;
    const FVector2D ViewportSize = Geometry.GetLocalSize();
    if (!GetLockOnTarget() || ViewportSize.X <= 0.0 || ViewportSize.Y <= 0.0) return;
    if (UpdateArmorDockPlacement(Geometry, DeltaTime)) return;
    UpdateHealthAutoPlacement(Geometry, DeltaTime);
    if (IsHealthInfoFixed())
    {
        UpdateFixedInfoPlacement(Geometry, DeltaTime);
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
            bInfoDetached = GetPresentation().DisplayMode == ETerTargetInfoDisplayMode::LeaderLine;
        }
        if (IsInfoAttached())
        {
            const FVector2D Corner = ScreenBounds.GetCenter()
                + (ScreenBounds.Min - ScreenBounds.GetCenter()) * MarkerExpansion;
            const float InnerPadding = FMath::Max(0.0f, GetPresentation().AttachedBorderPadding)
                / FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
            FVector2D Position(ScreenBounds.GetCenter().X - PanelSize.X * 0.5,
                Corner.Y - PanelSize.Y - InnerPadding);
            if (bHealthReturning && bHasInfoPosition)
            {
                const FVector2D Goal = Position;
                const double Alpha = GetInfoFollowAlpha(DeltaTime);
                Position = FMath::Lerp(InfoPositionRatio * HUDSize, Goal, Alpha);
                if (Position.Equals(Goal, 0.5)) bHealthReturning = false;
            }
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
    const UTerTargetInfoWidget* Parent = ParentHUD.Get();
    if (Parent && GetScanSequence())
    {
        // 파츠 아머 패널은 부모가 계산한 리드라인 배치 자리로 이동한다.
        // 자리가 없으면 체력 패널 아래 합류 경로로 넘긴다.
        if (!ArmorLeaderGoal.IsSet())
        {
            UpdateFallbackInfoPlacement(Geometry, DeltaTime);
            return;
        }
        const FVector2D Goal = ArmorLeaderGoal.GetValue();
        ArmorPanelGoalRatio = Goal / HUDSize;
        const FVector2D Position = bHasInfoPosition && ArmorFocusPhase != EArmorFocusPhase::MovingOut
            ? FMath::Lerp(InfoPositionRatio * HUDSize, Goal, GetInfoFollowAlpha(DeltaTime)) : Goal;
        bHasInfoPosition = true;
        InfoPositionRatio = Position / HUDSize;
        SetInfoPanelPosition(Position);
        if (MarkerPhase >= ETerTargetMarkerPhase::Hold)
        {
            InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
        }
        return;
    }
    float SafeTop = HUDSize.Y * FMath::Clamp(TopExcludedRatio, 0.0f, 0.45f);
    float SafeBottom = HUDSize.Y * (1.0f - FMath::Clamp(BottomExcludedRatio, 0.0f, 0.45f));
    // 아머 패널은 부모 TargetInfo가 표시하는 마커 영역을 기준으로 배치한다.
    const FBox2D& TargetPlacementBounds = Parent && Parent->ScreenBounds.bIsValid
        ? Parent->ScreenBounds : ScreenBounds;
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
    const auto ScaledBounds = [](const FBox2D& Bounds, double Ratio, double Margin)
    {
        const FVector2D Extent = Bounds.GetSize() * (0.5 * Ratio) + FVector2D(Margin);
        return FBox2D(Bounds.GetCenter() - Extent, Bounds.GetCenter() + Extent);
    };
    const double InnerRatio = FMath::Clamp(ImmediateAvoidanceRatio, 0.0f, 1.0f);
    const double OuterRatio = FMath::Max(1.0f, DelayedAvoidanceRatio);
    FBox2D TargetAvoidBounds = ScaledBounds(TargetPlacementBounds, OuterRatio, Gap);
    TArray<FBox2D>& Obstacles = PlacementObstacleScratch;
    Obstacles.Reset();
    Obstacles.Reserve(2 + ExtraAvoidanceBounds.Num() + ExtraActorAvoidanceBounds.Num());
    Obstacles.Add(TargetAvoidBounds);
    if (PlayerScreenBounds.bIsValid)
    {
        Obstacles.Add(ScaledBounds(PlayerScreenBounds, OuterRatio, PlayerGap));
    }
    // 기존 패널과 명시적으로 등록한 회피 대상은 대기 시간 없이 피한다.
    TArray<FBox2D>& ImmediateObstacles = ImmediateObstacleScratch;
    ImmediateObstacles.Reset();
    ImmediateObstacles.Reserve(Obstacles.Max());
    ImmediateObstacles.Add(ScaledBounds(TargetPlacementBounds, InnerRatio, 0.0));
    if (PlayerScreenBounds.bIsValid)
    {
        ImmediateObstacles.Add(ScaledBounds(PlayerScreenBounds, InnerRatio, 0.0));
    }
    for (const FBox2D& Bounds : ExtraAvoidanceBounds)
    {
        Obstacles.Add(FBox2D(Bounds.Min - FVector2D(PanelGap), Bounds.Max + FVector2D(PanelGap)));
    }
    for (const FBox2D& Bounds : ExtraActorAvoidanceBounds)
    {
        Obstacles.Add(FBox2D(Bounds.Min - FVector2D(Gap), Bounds.Max + FVector2D(Gap)));
    }
    for (int32 Index = PlayerScreenBounds.bIsValid ? 2 : 1; Index < Obstacles.Num(); ++Index)
    {
        ImmediateObstacles.Add(Obstacles[Index]);
    }
    FVector2D EdgeTolerance = FVector2D::ZeroVector;
    const auto ClampPosition = [&](FVector2D Position)
    {
        Position.X = FMath::Clamp(Position.X, -EdgeTolerance.X,
            HUDSize.X - PanelSize.X + EdgeTolerance.X);
        Position.Y = FMath::Clamp(Position.Y, double(SafeTop),
            FMath::Max(double(SafeTop), SafeBottom - PanelSize.Y));
        return Position;
    };
    const auto IsPanelClear = [&](const FVector2D& Position)
    {
        return IsPlacementAreaClear(FBox2D(Position, Position + PanelSize), Obstacles);
    };

    const FVector2D TargetCenter = TargetPlacementBounds.GetCenter();
    const bool bArmorOnLeft = Parent && ScreenBounds.GetCenter().X < TargetCenter.X;
    const bool bArmorAbove = Parent && ScreenBounds.GetCenter().Y <= TargetCenter.Y;
    const auto PushPanelClear = [&](FVector2D& Position)
    {
        if (PanelSize.Y > SafeBottom - SafeTop) return false;
        if (Parent)
        {
            // 기존 높이에서 좌우 공간을 먼저 찾고, 불가능할 때만 위아래로 이동한다.
            const double PartY = bArmorAbove ? ScreenBounds.Min.Y - Gap - PanelSize.Y
                : ScreenBounds.Max.Y + Gap;
            TArray<double, TInlineAllocator<5>> Heights = { PartY, Position.Y,
                double(SafeTop), SafeBottom - PanelSize.Y };
            for (const FBox2D& Obstacle : Obstacles)
            {
                Heights.Add(Obstacle.Min.Y - PanelSize.Y);
                Heights.Add(Obstacle.Max.Y);
            }
            const bool bPreferredSide = bArmorOnLeft
                ? Position.X + PanelSize.X <= TargetPlacementBounds.GetCenter().X
                : Position.X >= TargetPlacementBounds.GetCenter().X;
            const bool bPreferredHeight = bArmorAbove
                ? Position.Y + PanelSize.Y * 0.5 <= TargetPlacementBounds.GetCenter().Y
                : Position.Y + PanelSize.Y * 0.5 >= TargetPlacementBounds.GetCenter().Y;
            if (bPreferredSide && bPreferredHeight && Position == ClampPosition(Position)
                && IsPanelClear(Position)) return true;
            const double StableY = bHasInfoPosition ? Position.Y : PartY;
            for (int32 HeightPass = 0; HeightPass < 3; ++HeightPass)
            {
                double BestDistance = TNumericLimits<double>::Max();
                FVector2D Result = Position;
                bool bFound = false;
                for (int32 SideIndex = 0; SideIndex < 2; ++SideIndex)
                {
                    const bool bLeft = SideIndex == 0 ? bArmorOnLeft : !bArmorOnLeft;
                    const bool bAlreadyOnSide = bLeft
                        ? Position.X + PanelSize.X <= TargetAvoidBounds.Min.X
                        : Position.X >= TargetAvoidBounds.Max.X;
                    const double X = bAlreadyOnSide ? Position.X : bLeft
                        ? TargetAvoidBounds.Min.X - PanelSize.X : TargetAvoidBounds.Max.X;
                    for (double Y : Heights)
                    {
                        const FVector2D Candidate = ClampPosition(FVector2D(X, Y));
                        const bool bOnSide = bLeft
                            ? Candidate.X + PanelSize.X <= TargetAvoidBounds.Min.X
                            : Candidate.X >= TargetAvoidBounds.Max.X;
                        const bool bInPreferredHeight = bArmorAbove
                            ? Candidate.Y + PanelSize.Y * 0.5 <= TargetPlacementBounds.GetCenter().Y
                            : Candidate.Y + PanelSize.Y * 0.5 >= TargetPlacementBounds.GetCenter().Y;
                        const bool bKeepHeight = FMath::IsNearlyEqual(Candidate.Y, StableY, 0.5);
                        const double Distance = FMath::Abs(Candidate.Y - StableY) * 4.0
                            + FMath::Abs(Candidate.X - Position.X);
                        if (bOnSide && (HeightPass > 0 || (SideIndex == 0 && bInPreferredHeight))
                            && (HeightPass != 1 || bKeepHeight)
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
                const FVector2D Offset = Candidate - Preferred;
                const double Distance = FMath::Square(Offset.X) + FMath::Square(Offset.Y);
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
        PreferredHeight = bArmorAbove ? ScreenBounds.Min.Y - Gap - PanelSize.Y : ScreenBounds.Max.Y + Gap;
    }
    const double PreferredY = FMath::Clamp(PreferredHeight,
        double(SafeTop), FMath::Max(double(SafeTop), SafeBottom - PanelSize.Y));
    const double InitialX = bArmorOnLeft
        ? TargetAvoidBounds.Min.X - PanelSize.X : TargetAvoidBounds.Max.X;
    const FVector2D InitialPosition = ClampPosition(FVector2D(InitialX, PreferredY));
    const FVector2D PreviousPosition = bHasInfoPosition ? InfoPositionRatio * HUDSize : InitialPosition;
    FVector2D Position = PreviousPosition;
    const FBox2D PlayerAvoidBounds = PlayerScreenBounds.bIsValid
        ? ScaledBounds(PlayerScreenBounds, OuterRatio, PlayerGap) : FBox2D(ForceInit);
    const bool bWaitForAvoidance = ShouldWaitForAvoidance(
        FBox2D(PreviousPosition, PreviousPosition + PanelSize), TargetAvoidBounds,
        PlayerAvoidBounds, ImmediateObstacles,
        PreviousPosition != ClampPosition(PreviousPosition), DeltaTime);
    if (bHasInfoPosition && !bWaitForAvoidance)
    {
        // 수평 위치는 유지하되 몬스터와의 최대 거리를 초과한 만큼만 보정한다.
        const double TowardTarget = TargetPlacementBounds.Min.X > Position.X + PanelSize.X
            ? TargetPlacementBounds.Min.X - Position.X - PanelSize.X
            : FMath::Min(TargetPlacementBounds.Max.X - Position.X, 0.0);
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
    if (bHealthReturning) Goal.Y = PreferredY;
    bool bPlacementFound = bWaitForAvoidance || PushPanelClear(Goal);
    if (!bPlacementFound && Parent
        && (ArmorPlacementOverlapTolerance > 0.0f || ArmorPlacementEdgeTolerance > 0.0f))
    {
        // 일반 배치가 실패했을 때만 안전 여백을 풀고 작은 겹침을 허용해 다시 찾는다.
        const FVector2D MaximumTolerance = PanelSize * 0.25;
        EdgeTolerance = MaximumTolerance.ComponentMin(FVector2D(
            FMath::Max(0.0f, ArmorPlacementEdgeTolerance) / Scale));
        SafeTop = -EdgeTolerance.Y;
        SafeBottom = HUDSize.Y + EdgeTolerance.Y;
        const FVector2D OverlapTolerance = MaximumTolerance.ComponentMin(FVector2D(
            FMath::Max(0.0f, ArmorPlacementOverlapTolerance) / Scale));
        for (FBox2D& Obstacle : Obstacles)
        {
            const FVector2D Inset = OverlapTolerance.ComponentMin(Obstacle.GetSize() * 0.5);
            Obstacle = FBox2D(Obstacle.Min + Inset, Obstacle.Max - Inset);
        }
        TargetAvoidBounds = Obstacles[0];
        bPlacementFound = PushPanelClear(Goal);
    }
    if (!bPlacementFound)
    {
        UpdateFallbackInfoPlacement(Geometry, DeltaTime);
        return;
    }
    if (bHasInfoPosition && ArmorFocusPhase != EArmorFocusPhase::MovingOut)
    {
        const FVector2D Waypoint = FindInfoMovementWaypoint(PreviousPosition, Goal, PanelSize, HUDSize, Obstacles);
        Position = FMath::Lerp(PreviousPosition, Waypoint, GetInfoFollowAlpha(DeltaTime));
    }
    else
    {
        // 최초 위치는 즉시 설정하고 이후 이동은 보간한다.
        Position = Goal;
    }
    bHasInfoPosition = true;
    if (Position.Equals(Goal, 0.5)) bHealthReturning = false;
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
    const TArray<FBox2D>& Obstacles)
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
    if (!GetLockOnTarget() || !InfoPanel || !bTargetInfoEnabled) return;
    // 아머 배치 실패를 구분한다. 최초 표시는 합류하고, 포커스 중에는 설정된 시간을 유지한다.
    bInfoFallback = true;
    if (ParentHUD.IsValid()) return;
    const FVector2D Size = Geometry.GetLocalSize();
    if (Size.IsNearlyZero()) return;
    const FVector2D Goal = GetHealthScreenTopPosition(Geometry);
    const double Alpha = GetInfoFollowAlpha(DeltaTime);
    const FVector2D Position = bHasInfoPosition
        ? FMath::Lerp(InfoPositionRatio * Size, Goal, Alpha) : Goal;
    bHasInfoPosition = true;
    InfoPositionRatio = Position / Size;
    SetInfoPanelPosition(Position);
    // 일반 배치가 불가능할 때만 중앙 상단 고정 HUD를 사용한다.
    InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UTerTargetInfoWidget::SetInfoPanelPosition(FVector2D Position)
{
    if (!ParentHUD.IsValid() && HealthDockLift > 0.0f)
    {
        Position.Y = FMath::Max(0.0, Position.Y - HealthDockLift);
    }
    // 이동 전용 컨테이너의 원점·정렬·크기는 Designer에서 설정한다.
    InfoPanel->SetRenderTranslation(Position);
}

// --- 머티리얼 / 표시 애니메이션 -----------------------------------------------------------------------------

void UTerTargetInfoWidget::RefreshMaterials()
{
    MarkerMID = nullptr;
    LeaderMID = nullptr;
    LeaderBrush.SetResourceObject(nullptr);
    if (MarkerMaterial)
    {
        MarkerMID = UMaterialInstanceDynamic::Create(MarkerMaterial, this);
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
    UTerUIEffectLibrary::ApplyOpacity(this, ToggleStartOpacity * (1.0f - Progress) * Pulse);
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
        if (bClearTargetAfterHide) ClearLockOnTarget();
    }
}

void UTerTargetInfoWidget::ResetMarkerAnimation()
{
    ScanExitAt = -1.0f;
    ArmorPanelGoalRatio.Reset();
    ArmorLeaderGoal.Reset();
    ArmorLeaderSide = 0;
    ArmorLeaderRank = INDEX_NONE;
    bArmorLeaderDrawn = false;
    ArmorLeaderDrawElapsed = 0.0f;
    ArmorReorderElapsed = 0.0f;
    bArmorOrderCaptured = false;
    if (CornerScanMarker) CornerScanMarker->ResetTracking();
    bHealthAtScreenTop = false;
    bHealthReturning = false;
    HealthTopHoldElapsed = -1.0f;
    ResetArmorDocking();
    if (!ParentHUD.IsValid())
    {
        for (UTerTargetInfoWidget* Armor : ArmorWidgets)
        {
            if (IsValid(Armor)) Armor->ResetArmorDocking();
        }
        NextArmorDockOrder = 0;
        HealthDockLift = 0.0f;
        HealthDockLiftStart = 0.0f;
        HealthDockLiftGoal = 0.0f;
        HealthDockElapsed = 0.0f;
    }
    bTargetChangeAnimation = false;
    bLockOnEntryPending = GetLockOnTarget() != nullptr && !ParentHUD.IsValid();
    ScanElapsed = 0.0f;
    bWasInfoBorderAttached = false;
    InfoBorderFadeElapsed = -1.0f;
    ResetTextReveal();
    bInfoDetached = false;
    MarkerPhase = GetLockOnTarget() ? ETerTargetMarkerPhase::Dot : ETerTargetMarkerPhase::None;
    MarkerExpansion = 0.0f;
    ResetLeaderAnimation();
    InfoRevealPhase = EInfoRevealPhase::Waiting;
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
    bLockOnEntryPending = false;
    bHasInfoPosition = false;
    bInfoDetached = true;
    ScanElapsed = GetScanSequence() ? GetScanSequence()->GetEntranceEndTime()
        : GetScanEraseStartTime() + GetScanEraseDuration();
    MarkerPhase = ETerTargetMarkerPhase::Settled;
    MarkerExpansion = 0.0f;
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

// --- Corner Scan 시간 / 그리기 ------------------------------------------------------------------------

const FTerTargetInfoScanSequence* UTerTargetInfoWidget::GetScanSequence() const
{
    const UTerTargetInfoProfile* Profile = GetTargetProfile();
    return Profile ? &Profile->ScanSequence : nullptr;
}

float UTerTargetInfoWidget::GetScanInnerExpandDuration() const
{
    return FMath::Max(0.0f, CornerScan.InnerExpandDuration);
}

float UTerTargetInfoWidget::GetScanInnerArrivalTime() const
{
    return CornerScan.GetCornerArrivalTime() + FMath::Max(0.0f, CornerScan.DotDuration)
        + GetScanInnerExpandDuration();
}

float UTerTargetInfoWidget::GetScanInnerEndTime() const
{
    return GetScanInnerArrivalTime()
        + FMath::Max(0.0f, CornerScan.InnerBlinkDuration)
        + FMath::Max(0.0f, CornerScan.InnerFadeDuration);
}

float UTerTargetInfoWidget::GetScanEraseStartTime() const
{
    return GetScanInnerEndTime() + FMath::Max(0.0f, CornerScan.HoldDuration);
}

bool UTerTargetInfoWidget::IsScanInfoReady() const
{
    const FTerTargetInfoScanSequence* Sequence = GetScanSequence();
    return ScanElapsed >= (Sequence ? Sequence->CornerDuration : GetScanInnerEndTime());
}

bool UTerTargetInfoWidget::IsLeaderReady() const
{
    if (const FTerTargetInfoScanSequence* Sequence = GetScanSequence())
    {
        if (ParentHUD.IsValid())
        {
            return ArmorFocusPhase != EArmorFocusPhase::None
                || ScanElapsed >= Sequence->GetEntranceEndTime();
        }
        return ScanElapsed >= Sequence->CornerDuration;
    }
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
    return UTerUIEffectLibrary::EvaluateProgress(Curve, Time, bEaseOut);
}

void UTerTargetInfoWidget::UpdateMarker(float DeltaTime)
{
    if (ArmorFocusPhase != EArmorFocusPhase::None) return;
    if (!GetLockOnTarget())
    {
        MarkerPhase = ETerTargetMarkerPhase::None;
        return;
    }
    const FTerTargetInfoScanSequence* Sequence = GetScanSequence();
    if (!ScreenBounds.bIsValid && !Sequence) return;
    ScanElapsed += FMath::Max(0.0f, DeltaTime);
    if (Sequence && !ParentHUD.IsValid() && ScanExitAt < 0.0f
        && ScanElapsed >= Sequence->GetEntranceEndTime() && bArmorWidgetsCreated
        && !ArmorWidgets.ContainsByPredicate([](const UTerTargetInfoWidget* Armor)
        {
            if (!IsValid(Armor) || Armor->bArmorDockedOnce) return false;
            const UTerArmorInfoWidget* ArmorWidget = Cast<UTerArmorInfoWidget>(Armor);
            return !ArmorWidget || !ArmorWidget->IsSignalLossCollapsed();
        }))
    {
        ScanExitAt = ScanElapsed + Sequence->ExitDelay;
        if (APawn* Pawn = GetOwningPlayerPawn())
        {
            if (UTerLockOnComponent* LockOn = Pawn->FindComponentByClass<UTerLockOnComponent>())
            {
                LockOn->SetLockOnHighlightRemaining(GetLockOnTarget()->GetTargetActor(),
                    Sequence->ExitDelay + Sequence->ExitDuration);
            }
        }
    }
    const float DotEnd = Sequence ? 0.0f : FMath::Max(0.0f, CornerScan.CornerBlinkDuration);
    const float GrowEnd = Sequence ? Sequence->CornerDuration : CornerScan.GetCornerArrivalTime();
    const float EraseStart = Sequence ? (ScanExitAt >= 0.0f ? ScanExitAt : MAX_flt)
        : GetScanEraseStartTime();
    // 합류형 아머는 복호화 후 Hold가 끝날 때까지 축소를 미루고, 축소가 끝나면 합류한다.
    if (!Sequence && ParentHUD.IsValid() && ArmorEndMode == ETerArmorInfoEndMode::DockBelowHealth
        && ArmorDockPhase == EArmorDockPhase::Leader
        && ArmorLeaderElapsed < FMath::Max(0.0f, ArmorLeaderHoldDuration))
    {
        ScanElapsed = FMath::Min(ScanElapsed, EraseStart);
    }
    const float EraseEnd = EraseStart + (Sequence ? Sequence->ExitDuration : GetScanEraseDuration());
    // Hold는 외부 모서리 완성 이벤트이며, 내부 점 소멸 이벤트와 별도로 아머를 시작한다.
    MarkerPhase = ScanElapsed < DotEnd ? ETerTargetMarkerPhase::Dot
        : ScanElapsed < GrowEnd ? ETerTargetMarkerPhase::RoundedSquare
        : ScanElapsed < EraseStart ? ETerTargetMarkerPhase::Hold
        : ScanElapsed < EraseEnd ? ETerTargetMarkerPhase::Shrink
        : ETerTargetMarkerPhase::Settled;
    if (bReusingCompletedLockOnEntry || (Sequence && bTargetChangeAnimation)) MarkerPhase = ETerTargetMarkerPhase::Settled;
    const float EraseElapsed = FMath::Max(0.0f, ScanElapsed - EraseStart);
    // 선 조각은 원래 바운드에서 소멸하고, 리드라인 연결점만 렌더 바운드 중앙으로 수렴한다.
    const float EraseDuration = EraseEnd - EraseStart;
    MarkerExpansion = Sequence ? 1.0f : 1.0f - EvaluateScanProgress(CornerScan.LeaderConvergeCurve,
        EraseElapsed / FMath::Max(UE_SMALL_NUMBER, EraseDuration));
    // 스캔 시퀀스의 락온 연출은 타겟 코너스캔이 완전히 사라질 때 끝난다.
    const float EntryEnd = Sequence ? (ScanExitAt >= 0.0f ? EraseEnd : MAX_flt) : EraseStart;
    if (bTargetInfoEnabled && bLockOnEntryPending && ScanElapsed >= EntryEnd)
    {
        // Tick이 Shrink 구간을 건너뛰어도 완료를 놓치지 않으며 아머는 완료를 통보하지 않는다.
        bLockOnEntryPending = false;
        AActor* TargetActor = GetLockOnTarget()->GetTargetActor();
        OnLockOnEntryFinished.Broadcast(TargetActor);
        if (TargetActor && GetOwningPlayer() && UGameplayMessageSubsystem::HasInstance(this))
        {
            FTerLockOnEntryCompletedMessage Message;
            Message.PlayerController = GetOwningPlayer();
            Message.TargetActor = TargetActor;
            UGameplayMessageSubsystem::Get(this).BroadcastMessage(
                TerTargetInfoTags::Message_LockOn_EntryCompleted, Message);
        }
    }
}

void UTerTargetInfoWidget::UpdateInfoReveal(float DeltaTime)
{
    UpdateInfoBorder(DeltaTime);
    if (!InfoPanel) return;
    if (const FTerTargetInfoScanSequence* Sequence = GetScanSequence(); Sequence && !ParentHUD.IsValid())
    {
        const float Age = ScanElapsed - Sequence->CornerDuration;
        const float Alpha = bReusingCompletedLockOnEntry ? 1.0f : Age < 0.0f ? 0.0f : Age < Sequence->HealthBlinkDuration
            ? UTerUIEffectLibrary::GetToggleBlink(Age / Sequence->HealthBlinkDuration, 3) : 1.0f;
        UTerUIEffectLibrary::ApplyOpacity(InfoPanel, Alpha);
        if (UsesBossHealthPanel()) UTerUIEffectLibrary::ApplyOpacity(BossHealthPanel, Alpha);
        if (Age >= 0.0f && InfoRevealPhase != EInfoRevealPhase::Complete)
        {
            InfoRevealPhase = EInfoRevealPhase::Complete;
            InfoPanel->SetRenderScale(FVector2D(1.0, 1.0));
            if (UPanelWidget* Panel = Cast<UPanelWidget>(InfoPanel))
            {
                for (UWidget* Content : Panel->GetAllChildren())
                {
                    if (Content != NormalArmorLayout.Get() && !Cast<UTextBlock>(Content)) Content->SetRenderOpacity(1.0f);
                }
            }
        }
        return;
    }
    if (const FTerTargetInfoScanSequence* Sequence = GetScanSequence(); Sequence && ParentHUD.IsValid()
        && ArmorDockPhase == EArmorDockPhase::Leader && ArmorFocusPhase == EArmorFocusPhase::None && !bInfoFallback)
    {
        // 파츠 아머: 리드라인이 본 쪽에서 패널까지 다 뻗은 뒤, 위젯이 3번 깜빡이며 나타난다.
        const float BlinkAge = bArmorLeaderDrawn ? ArmorLeaderDrawElapsed - Sequence->ArmorLeaderDuration : -1.0f;
        const float BlinkDuration = Sequence->ArmorPanelBlinkDuration;
        const float Alpha = BlinkAge < 0.0f ? 0.0f : BlinkAge < BlinkDuration
            ? UTerUIEffectLibrary::GetToggleBlink(BlinkAge / BlinkDuration, 3) : 1.0f;
        InfoRevealPhase = BlinkAge < 0.0f ? EInfoRevealPhase::Waiting
            : BlinkAge < BlinkDuration ? EInfoRevealPhase::Info : EInfoRevealPhase::Complete;
        InfoLineProgress = 0.0f;
        InfoPanel->SetRenderScale(FVector2D(1.0, 1.0));
        InfoPanel->SetRenderOpacity(Alpha);
        if (UPanelWidget* Panel = Cast<UPanelWidget>(InfoPanel))
        {
            for (UWidget* Content : Panel->GetAllChildren())
            {
                if (!Cast<UTextBlock>(Content)) Content->SetRenderOpacity(1.0f);
            }
        }
        return;
    }
    if (bInfoFallback || IsInfoAttached() || IsHealthInfoFixed())
    {
        // 부착·고정·대체 패널은 리드라인 완료를 기다리지 않는다.
        InfoRevealPhase = EInfoRevealPhase::Complete;
    }
    if (InfoRevealPhase == EInfoRevealPhase::Waiting
        && (!GetScanSequence() || !ParentHUD.IsValid() || bArmorLeaderDrawn)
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
    InfoLineProgress = GetScanSequence() && ParentHUD.IsValid() ? 0.0f
        : InfoRevealPhase == EInfoRevealPhase::Line ? Progress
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
    const FVector2D Min = GetInfoPanelPosition(Geometry) - BorderPadding;
    const FVector2D Max = Min + InfoPanel->GetDesiredSize() + BorderPadding * 2.0;
    const TArray<FVector2D> Points = { Min, FVector2D(Max.X, Min.Y), Max,
        FVector2D(Min.X, Max.Y), Min };
    FLinearColor Color = LeaderMID
        ? LeaderMID->K2_GetVectorParameterValue(TEXT("MarkerColor")) : MarkerColor;
    Color *= Tint;
    Color.A *= Alpha * InfoPanel->GetRenderOpacity();
    UTerUIEffectLibrary::MakeStroke(OutDrawElements, LayerId, Geometry, Points, Color,
        FMath::Max(0.1f, Settings.AttachedBorderThickness) / Scale);
}

// --- 적 정보 행 / 시간차 문자 복원 --------------------------------------------------------------------------

void UTerTargetInfoWidget::BindTargetInfoRows()
{
    if (InfoKind == ETerTargetInfoKind::Armor) return;
    UUserWidget* Panel = Cast<UUserWidget>(MarkerInfoPanel);
    if (!Panel) return;
    // BP가 배치한 패널의 텍스트·시각 요소만 연결한다. 런타임에 트리를 재구성하지 않는다.
    MarkerInfoPanel->SetVisibility(ESlateVisibility::Hidden);
    MarkerNameText = Cast<UTextBlock>(Panel->GetWidgetFromName(TEXT("MarkerNameText")));
    TargetShieldText = Cast<UTextBlock>(Panel->GetWidgetFromName(TEXT("TargetShieldText")));
    TargetDistanceText = Cast<UTextBlock>(Panel->GetWidgetFromName(TEXT("TargetDistanceText")));
    ScanInfoVisuals.Reset();
    CacheScanInfoVisuals(Panel);
}

void UTerTargetInfoWidget::CacheScanInfoVisuals(UWidget* Widget)
{
    if (!Widget) return;
    UImage* Image = Cast<UImage>(Widget);
    UBorder* Border = Cast<UBorder>(Widget);
    if (Image || Border)
    {
        FTerTargetScanVisual& Visual = ScanInfoVisuals.AddDefaulted_GetRef();
        Visual.Widget = Widget;
        Visual.BaseColor = Image ? Image->GetColorAndOpacity() : Border->GetBrushColor();
        Visual.Row = GetScanInfoVisualRow(Widget);
    }
    if (UUserWidget* UserWidget = Cast<UUserWidget>(Widget))
        CacheScanInfoVisuals(UserWidget->GetRootWidget());
    else if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
    {
        for (UWidget* Child : Panel->GetAllChildren()) CacheScanInfoVisuals(Child);
    }
}

int32 UTerTargetInfoWidget::GetScanInfoVisualRow(const UWidget* Widget) const
{
    const UTextBlock* Rows[] = {MarkerNameText, TargetShieldText, TargetDistanceText};
    // 가장 가까운 공통 부모를 가진 정보 행에 연결한다. 전체 배경은 첫 행을 따른다.
    for (const UWidget* Parent = Widget; Parent; Parent = Parent->GetParent())
    {
        for (int32 Row = 0; Row < UE_ARRAY_COUNT(Rows); ++Row)
        {
            for (const UWidget* TextParent = Rows[Row]; TextParent;
                TextParent = TextParent->GetParent())
            {
                if (Parent == TextParent) return Row;
            }
        }
    }
    return 0;
}

void UTerTargetInfoWidget::UpdateScanInfoVisuals()
{
    for (const FTerTargetScanVisual& Visual : ScanInfoVisuals)
    {
        if (!Visual.Widget) continue;
        const bool bBlink = Visual.Widget->IsA<UImage>()
            ? bScanInfoBlinkImages : bScanInfoBlinkBorders;
        float Alpha = 0.0f;
        for (const FTerTargetTextLine& Line : TextLines)
        {
            if (!Line.bMarkerText || Line.Row != Visual.Row) continue;
            const float Age = MarkerTextElapsed - GetTextRowDelay(Line);
            Alpha = GetScanInfoRowAppearAlpha(Age);
            Alpha *= GetScanInfoRowDisappearAlpha(Line.Row, Line.RevealSeed);
            break;
        }
        FLinearColor Color = Visual.BaseColor;
        if (bBlink) Color.A *= Alpha;
        // 보더 배경만 점멸시켜 자식 텍스트의 알파가 중복 적용되는 것을 막는다.
        if (UImage* Image = Cast<UImage>(Visual.Widget)) Image->SetColorAndOpacity(Color);
        else if (UBorder* Border = Cast<UBorder>(Visual.Widget)) Border->SetBrushColor(Color);
    }
}

void UTerTargetInfoWidget::UpdateMarkerInfo(float DeltaTime)
{
    if (!MarkerInfoPanel) return;
    if (bReusingCompletedLockOnEntry)
    {
        MarkerInfoPanel->SetVisibility(ESlateVisibility::Hidden);
        return;
    }
    // 마커가 먼저 종료되어도 줄별 점멸 시계는 압축하거나 중단하지 않는다.
    if (ScanInfoDisappearElapsed >= 0.0f)
        ScanInfoDisappearElapsed += FMath::Max(0.0f, DeltaTime);
    else if (bMarkerTextStarted && MarkerTextElapsed >= GetScanInfoRevealEndTime()
        && (bTargetChangeAnimation || MarkerPhase >= ETerTargetMarkerPhase::Shrink))
        ScanInfoDisappearElapsed = 0.0f;
    const bool bMarkerVisible = (!ParentHUD.IsValid() && GetScanSequence() && IsScanInfoReady()) || bTargetChangeAnimation
        || (MarkerPhase >= ETerTargetMarkerPhase::RoundedSquare
            && MarkerPhase < ETerTargetMarkerPhase::Settled);
    const bool bDisappearing = ScanInfoDisappearElapsed >= 0.0f
        && ScanInfoDisappearElapsed < GetScanInfoDisappearDuration();
    const bool bVisible = bTargetInfoEnabled && ScreenBounds.bIsValid
        && IsScanInfoReady()
        && (ScanInfoDisappearElapsed < 0.0f
            ? bMarkerVisible || bMarkerTextStarted : bDisappearing);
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
    return UTerUIEffectLibrary::GetScanInfoRowDelay(Row, Seed, Interval);
}

float UTerTargetInfoWidget::GetScanInfoBlinkPeriod(float Duration, float Interval)
{
    return UTerUIEffectLibrary::GetScanInfoBlinkPeriod(Duration, Interval);
}

float UTerTargetInfoWidget::GetScanInfoRowAppearAlpha(float Age) const
{
    return GetTextAppearAlpha(Age, ScanInfoRowAppearDuration, ScanInfoAppearBlinkInterval);
}

float UTerTargetInfoWidget::GetTextAppearAlpha(float Age, float Duration, float BlinkInterval)
{
    return UTerUIEffectLibrary::GetTextAppearAlpha(Age, Duration, BlinkInterval);
}

float UTerTargetInfoWidget::GetScanInfoDisappearDuration() const
{
    return GetScanInfoRowDisappearDuration()
        + 2.0f * FMath::Max(0.0f, ScanInfoRowDisappearInterval) * 1.4f;
}

float UTerTargetInfoWidget::GetScanInfoRowDisappearDuration() const
{
    if (ScanInfoRowDisappearDuration <= 0.0f) return 0.0f;
    // 재락온·타겟 교체도 최초 스캔과 같은 소멸 시간 하한을 사용한다.
    const float MarkerDuration = bScanInfoMatchMarkerShrinkDuration ? GetScanEraseDuration() : 0.0f;
    return FMath::Max3(ScanInfoRowDisappearDuration, MarkerDuration,
        2.0f * FMath::Max(0.01f, ScanInfoDisappearBlinkInterval));
}

float UTerTargetInfoWidget::GetScanInfoDisappearStaggerWindow() const
{
    const float Total = GetScanInfoDisappearDuration();
    const float BlinkTime = 2.0f * FMath::Max(0.01f, ScanInfoDisappearBlinkInterval);
    // 전체 종료 시각은 그대로 두고, 두 번 점멸할 시간을 남긴 나머지 안에서 지연을 벌린다.
    return FMath::Min(Total * FMath::Clamp(ScanInfoDisappearStaggerRatio, 0.0f, 0.8f),
        FMath::Max(0.0f, Total - BlinkTime));
}

float UTerTargetInfoWidget::GetScanInfoRevealEndTime() const
{
    float LastRowDelay = 0.0f;
    for (const FTerTargetTextLine& Line : TextLines)
    {
        if (Line.bMarkerText && Line.Widget)
            LastRowDelay = FMath::Max(LastRowDelay, GetTextRowDelay(Line));
    }
    const float AppearEnd = FMath::Max(0.0f, ScanInfoRowAppearDuration)
        + (ScanInfoRowAppearDuration > 0.0f ? FMath::Max(0.0f, TextAppearGlyphDelay) : 0.0f);
    // 마커 종료와 별개로 마지막 줄의 생성·복원·완료 점멸이 끝난 뒤 소멸한다.
    return LastRowDelay + FMath::Max(AppearEnd,
        GetTextRevealDuration(true) + FMath::Max(0.0f, TextCompleteBlinkDuration));
}

float UTerTargetInfoWidget::GetScanInfoRowDisappearAlpha(int32 Row, int32 Seed) const
{
    if (ScanInfoDisappearElapsed < 0.0f) return 1.0f;
    if (ScanInfoRowDisappearDuration <= 0.0f) return 0.0f;
    const float Window = GetScanInfoDisappearStaggerWindow();
    const float Duration = GetScanInfoDisappearDuration() - Window;
    const float Delay = GetScanInfoRowDelay(FMath::Clamp(Row, 0, 2), Seed, Window / 2.8f);
    const float Age = ScanInfoDisappearElapsed - Delay;
    if (Age < 0.0f) return 1.0f;
    if (Duration <= 0.0f || Age >= Duration) return 0.0f;
    // 기본 점멸의 꺼짐 구간이 30fps에서도 잡히도록 짧은 주기를 보정한다.
    const float Period = GetScanInfoBlinkPeriod(Duration, ScanInfoDisappearBlinkInterval);
    const float Phase = FMath::Fmod(Age, Period) / Period;
    if (Phase >= 0.5f) return 0.0f;
    const float Softness = FMath::Clamp(ScanInfoDisappearBlinkSoftness, 0.0f, 0.49f);
    float Pulse = 1.0f;
    if (Softness > 0.0f)
    {
        // 첫 점등은 밝게 시작하고, 이후 재점등과 소등의 경계를 함께 완화한다.
        if (Age >= Period) Pulse = FMath::SmoothStep(0.0f, Softness, Phase);
        Pulse *= 1.0f - FMath::SmoothStep(0.5f - Softness, 0.5f, Phase);
    }
    const UCurveFloat* Curve = CornerScan.ScanInfoFadeCurve.Get();
    // 첫 주기는 충분한 밝기로 재생하고 이후 커브로 소멸한다.
    const float FadeProgress = (Age - Period) / FMath::Max(UE_SMALL_NUMBER, Duration - Period);
    const float Tail = FMath::Clamp(ScanInfoDisappearEndFadeDuration, 0.0f, Duration * 0.25f);
    const float EndAlpha = Tail > 0.0f
        ? 1.0f - FMath::SmoothStep(Duration - Tail, Duration, Age) : 1.0f;
    return Pulse * EndAlpha * (1.0f - EvaluateScanProgress(Curve, FadeProgress));
}

FText UTerTargetInfoWidget::MakeShieldSummary(const UTerTargetInfoViewModel* Target)
{
    return Target ? Target->GetShieldSummary() : FText::GetEmpty();
}

void UTerTargetInfoWidget::SetTargetDisplayName(FText Text)
{
    SetInfoText(TargetName, Text, 0);
}

void UTerTargetInfoWidget::SetTargetHealthText(FText Text)
{
    SetInfoText(TargetHealthText, Text, 1);
}

void UTerTargetInfoWidget::SetTargetMarkerSummary(FText Text)
{
    SetInfoText(MarkerNameText, Text, 0, true);
}

void UTerTargetInfoWidget::SetTargetShieldSummary(FText Text)
{
    SetInfoText(TargetShieldText, Text, 1, true);
}

void UTerTargetInfoWidget::RefreshTargetDistanceText()
{
    const UTerTargetInfoViewModel* Target = GetLockOnTarget();
    if (!Target || !TargetDistanceText) return;
    const APawn* Player = GetOwningPlayerPawn();
    const AActor* Enemy = Target->GetTargetActor();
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
    if (Line->Row != Row || Line->bMarkerText != bMarkerText)
    {
        Line->bGlyphAnimationComplete = false;
    }
    Line->Row = Row;
    Line->bMarkerText = bMarkerText;
    if (Line->FinalText.EqualTo(FinalText)) return;
    Line->FinalText = FinalText;
    Line->OriginalGlyphs = SplitTextCharacters(FinalText.ToString());
    Line->RestoreProgress.Reset();
    Line->bFinalTextApplied = false;
    Line->bGlyphAnimationComplete = false;
    const float End = GetTextRowDelay(*Line) + GetTextRevealDuration(bMarkerText);
    const bool bStarted = bMarkerText ? bMarkerTextStarted : bTextRevealStarted;
    const float Elapsed = bMarkerText ? MarkerTextElapsed : TextRevealElapsed;
    if (!bStarted || Elapsed >= End)
    {
        Text->SetText(FinalText);
        Line->bFinalTextApplied = true;
    }
}

FString UTerTargetInfoWidget::MakeScrambledText(const FString& Text, float Progress,
    const FString& Characters, int32 RevealSeed)
{
    return UTerUIEffectLibrary::MakeScrambledText(Text, Progress, Characters, RevealSeed);
}

FString UTerTargetInfoWidget::MakeScrambledText(const TArray<FString>& Glyphs,
    const TArray<float>& RestoreProgress, const TArray<FString>& RandomGlyphs, float Progress)
{
    return UTerUIEffectLibrary::MakeScrambledText(Glyphs, RestoreProgress, RandomGlyphs, Progress);
}

TArray<FString> UTerTargetInfoWidget::SplitTextCharacters(const FString& Text)
{
    return UTerUIEffectLibrary::SplitTextCharacters(Text);
}

TArray<float> UTerTargetInfoWidget::GetGlyphRestoreProgress(
    const TArray<FString>& Letters, int32 Seed)
{
    return UTerUIEffectLibrary::GetGlyphRestoreProgress(Letters, Seed);
}

float UTerTargetInfoWidget::GetTextRevealDuration(bool bScanInfo) const
{
    if (const FTerTargetInfoScanSequence* Sequence = GetScanSequence())
    {
        if (bScanInfo)
        {
            return FMath::Max(0.0f, bTargetChangeAnimation
                ? Sequence->ScanInfoTargetChangeTextRevealDuration : Sequence->ScanInfoLockOnTextRevealDuration);
        }
        if (ParentHUD.IsValid() || InfoKind == ETerTargetInfoKind::Armor)
        {
            return FMath::Max(0.0f, bTargetChangeAnimation
                ? Sequence->ArmorTargetChangeTextRevealDuration : Sequence->ArmorLockOnTextRevealDuration);
        }
        return FMath::Max(0.0f, bTargetChangeAnimation
            ? Sequence->TargetTargetChangeTextRevealDuration : Sequence->TargetLockOnTextRevealDuration);
    }
    // 복원 판정·글자 점멸·스캔 정보 유지 시간을 동일한 상황별 시간에 맞춘다.
    if (bScanInfo)
    {
        return FMath::Max(0.0f, bTargetChangeAnimation
            ? ScanInfoTargetChangeTextRevealDuration : ScanInfoTextRevealDuration);
    }
    return FMath::Max(0.0f,
        bTargetChangeAnimation ? TargetChangeTextRevealDuration : TextRevealDuration);
}

float UTerTargetInfoWidget::GetTextRowDelay(const FTerTargetTextLine& Line) const
{
    return Line.bMarkerText
        ? GetScanInfoRowDelay(Line.Row, Line.RevealSeed, ScanInfoRowAppearInterval)
        : Line.Row * FMath::Max(0.0f, TextRowStartInterval);
}

void UTerTargetInfoWidget::PrepareGlyphCache(FTerTargetTextLine& Line)
{
    if (Line.CachedRestoreSeed != Line.RevealSeed
        || Line.RestoreProgress.Num() != Line.OriginalGlyphs.Num())
    {
        Line.RestoreProgress = GetGlyphRestoreProgress(Line.OriginalGlyphs, Line.RevealSeed);
        Line.CachedRestoreSeed = Line.RevealSeed;
    }
    const FString Display = Line.Widget->GetText().ToString();
    if (Line.DisplayText == Display) return;
    Line.DisplayText = Display;
    Line.DisplayGlyphs = SplitTextCharacters(Display);
}

float UTerTargetInfoWidget::GetGlyphAnimationEndTime(bool bMarkerText) const
{
    const float AppearDuration = bMarkerText ? ScanInfoRowAppearDuration : TextAppearBlinkDuration;
    const float AppearDelay = AppearDuration > 0.0f ? FMath::Max(0.0f, TextAppearGlyphDelay) : 0.0f;
    return FMath::Max(AppearDuration + AppearDelay,
        GetTextRevealDuration(bMarkerText) + FMath::Max(0.0f, TextCompleteBlinkDuration));
}

void UTerTargetInfoWidget::UpdateGlyphBlink(FTerTargetTextLine& Line, float Age)
{
    const float RevealDuration = GetTextRevealDuration(Line.bMarkerText);
    const float AppearDuration = Line.bMarkerText
        ? ScanInfoRowAppearDuration : TextAppearBlinkDuration;
    const float AppearDelay = AppearDuration > 0.0f ? FMath::Max(0.0f, TextAppearGlyphDelay) : 0.0f;
    const float End = GetGlyphAnimationEndTime(Line.bMarkerText);
    if (Age >= End)
    {
        Line.GlyphLayout.Reset();
        Line.GlyphAlphas.Reset();
        Line.bGlyphAnimationComplete = true;
        return;
    }
    Line.bGlyphAnimationComplete = false;
    PrepareGlyphCache(Line);
    const TArray<FString>& Original = Line.OriginalGlyphs;
    TArray<FString>& Shown = Line.DisplayGlyphs;
    if (Shown.Num() > Original.Num()) Shown.SetNum(Original.Num());
    Line.GlyphAlphas.Init(1.0f, Original.Num());
    FRandomStream AppearRandom(Line.RevealSeed ^ 0x45A1);
    bool bNeedsGlyphPaint = false;
    FString Display;
    Display.Reserve(Line.DisplayText.Len());
    for (int32 Index = 0; Index < Original.Num(); ++Index)
    {
        const float RestoreAt = Line.RestoreProgress[Index] * RevealDuration;
        const bool bWhitespace = FChar::IsWhitespace(Original[Index][0]);
        const bool bRestored = Age >= RestoreAt || bWhitespace;
        // 생성 시점은 복원 시드와 분리해 고정한다. 줄 전체 대신 각 글자가 독립적으로 점멸한다.
        const float GlyphAge = Age - AppearRandom.FRand() * AppearDelay;
        if (!bWhitespace)
        {
            Line.GlyphAlphas[Index] = Line.bMarkerText ? GetScanInfoRowAppearAlpha(GlyphAge)
                : GetTextAppearAlpha(GlyphAge, AppearDuration, TextAppearBlinkInterval);
            // 미복원 글자는 50%, 원문으로 복원된 글자는 100%를 기준으로 점멸한다.
            Line.GlyphAlphas[Index] *= bRestored ? 1.0f : 0.5f;
        }
        if (bRestored && !bWhitespace && TextCompleteBlinkDuration > 0.0f)
        {
            Line.GlyphAlphas[Index] *= GetBlinkPulse(FMath::Clamp(
                (Age - RestoreAt) / TextCompleteBlinkDuration, 0.0f, 1.0f));
        }
        bNeedsGlyphPaint |= Line.GlyphAlphas[Index] < 0.9999f;
        if (!Shown.IsValidIndex(Index)) Shown.Add(Original[Index]);
        if (bRestored) Shown[Index] = Original[Index];
        Display += Shown[Index];
    }
    // 복원은 셔플 간격을 기다리지 않는다. 미복원 글자는 마지막 셔플 문자를 유지한다.
    if (Display != Line.DisplayText)
    {
        Line.DisplayText = Display;
        Line.Widget->SetText(FText::FromString(Display));
    }
    // 레이아웃 소유자는 SWidget만 필요하므로 CommonTextBlock의 래퍼에도 동일하게 적용한다.
    if (bNeedsGlyphPaint && !Line.GlyphLayout)
    {
        Line.GlyphLayout = FSlateTextLayout::Create(Line.Widget->GetCachedWidget().Get(),
            FTextBlockStyle());
    }
    if (!bNeedsGlyphPaint) Line.GlyphLayout.Reset();
    const float Alpha = bNeedsGlyphPaint ? 0.0f : Line.PaintAlpha;
    if (Line.Widget->GetRenderOpacity() != Alpha) Line.Widget->SetRenderOpacity(Alpha);
}

int32 UTerTargetInfoWidget::PaintGlyphText(const FPaintArgs& Args, const FSlateRect& CullingRect,
    FSlateWindowElementList& DrawElements, int32 LayerId,
    const FWidgetStyle& Style, bool bParentEnabled) const
{
    for (const FTerTargetTextLine& Line : TextLines)
    {
        if (!Line.Widget || !Line.GlyphLayout || Line.PaintAlpha <= 0.0f) continue;
        if (ParentHUD.IsValid() && !Line.bMarkerText && (!InfoPanel || !InfoPanel->IsVisible())) continue;
        float ParentAlpha = 1.0f;
        for (UWidget* Parent = Line.Widget->GetParent(); Parent; Parent = Parent->GetParent())
        {
            if (!Parent->IsVisible())
            {
                ParentAlpha = 0.0f;
                break;
            }
            ParentAlpha *= Parent->GetRenderOpacity();
            if (ParentAlpha <= 0.0f) break;
        }
        if (!Line.Widget->IsVisible() || ParentAlpha <= 0.0f) continue;
        FTextBlockStyle TextStyle;
        TextStyle.SetFont(Line.Widget->GetFont());
        TextStyle.SetColorAndOpacity(Line.Widget->GetColorAndOpacity());
        TextStyle.SetShadowOffset(Line.Widget->GetShadowOffset());
        TextStyle.SetShadowColorAndOpacity(Line.Widget->GetShadowColorAndOpacity());
        const FGeometry& Geometry = Line.Widget->GetCachedGeometry();
        Line.GlyphLayout->SetDefaultTextStyle(TextStyle);
        Line.GlyphLayout->SetScale(Geometry.Scale);
        Line.GlyphLayout->SetVisibleRegion(Geometry.GetLocalSize(), FVector2D::ZeroVector);
        Line.GlyphLayout->SetWrappingWidth(Line.Widget->GetAutoWrapText()
            ? Geometry.GetLocalSize().X : Line.Widget->GetWrapTextAt());
        // TextBlock의 보호된 레이아웃 설정도 가져와 Designer의 정렬·여백을 유지한다.
        const UClass* TextClass = Line.Widget->GetClass();
        const FProperty* Justify = FindFProperty<FProperty>(TextClass, TEXT("Justification"));
        const FProperty* Margin = FindFProperty<FProperty>(TextClass, TEXT("Margin"));
        const FProperty* Height = FindFProperty<FProperty>(TextClass, TEXT("LineHeightPercentage"));
        Line.GlyphLayout->SetJustification(static_cast<ETextJustify::Type>(
            *Justify->ContainerPtrToValuePtr<uint8>(Line.Widget)));
        Line.GlyphLayout->SetMargin(*Margin->ContainerPtrToValuePtr<FMargin>(Line.Widget));
        Line.GlyphLayout->SetLineHeightPercentage(
            *Height->ContainerPtrToValuePtr<float>(Line.Widget));
        Line.GlyphLayout->ClearLines();
        const TArray<FString>& Letters = Line.DisplayGlyphs;
        TSharedRef<FString> Text = MakeShared<FString>();
        TArray<TSharedRef<IRun>> Runs;
        for (int32 Index = 0; Index < Letters.Num(); ++Index)
        {
            if (Letters[Index].Contains(TEXT("\n")) || Letters[Index].Contains(TEXT("\r")))
            {
                Line.GlyphLayout->AddLine(FTextLayout::FNewLineData(Text, Runs));
                Text = MakeShared<FString>();
                Runs.Reset();
                continue;
            }
            const int32 Start = Text->Len();
            *Text += Letters[Index];
            FTextBlockStyle GlyphStyle = TextStyle;
            const float Alpha = Line.GlyphAlphas.IsValidIndex(Index)
                ? Line.GlyphAlphas[Index] : 1.0f;
            FLinearColor Color = TextStyle.ColorAndOpacity.GetColor(Style);
            Color.A *= Alpha;
            GlyphStyle.SetColorAndOpacity(Color);
            GlyphStyle.ShadowColorAndOpacity.A *= Alpha;
            GlyphStyle.Font.OutlineSettings.OutlineColor.A *= Alpha;
            Runs.Add(FSlateTextRun::Create(FRunInfo(), Text, GlyphStyle,
                FTextRange(Start, Text->Len())));
        }
        Line.GlyphLayout->AddLine(FTextLayout::FNewLineData(Text, Runs));
        Line.GlyphLayout->UpdateIfNeeded();
        FWidgetStyle PaintStyle = Style;
        PaintStyle.BlendColorAndOpacityTint(FLinearColor(1, 1, 1, Line.PaintAlpha * ParentAlpha));
        DrawElements.PushClip(FSlateClippingZone(Geometry));
        LayerId = Line.GlyphLayout->OnPaint(Args, Geometry, CullingRect, DrawElements,
            LayerId + 1, PaintStyle, bParentEnabled);
        DrawElements.PopClip();
    }
    return LayerId;
}

void UTerTargetInfoWidget::ResetTextReveal()
{
    if (TargetHealthPanel) TargetHealthPanel->SetRenderOpacity(0.0f);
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
        Line.GlyphLayout.Reset();
        Line.GlyphAlphas.Reset();
        Line.PaintAlpha = 0.0f;
        Line.bFinalTextApplied = true;
        Line.bGlyphAnimationComplete = false;
        Line.RevealSeed = FMath::Rand();
        if (!Line.Widget) continue;
        Line.Widget->SetText(Line.FinalText);
        Line.Widget->SetRenderOpacity(0.0f);
    }
}

void UTerTargetInfoWidget::UpdateTextReveal(float DeltaTime)
{
    if (!bTargetInfoEnabled) return;
    const bool bInfoReady = InfoPanel && InfoPanel->IsVisible()
        && InfoRevealPhase >= EInfoRevealPhase::Info;
    const bool bMarkerReady = MarkerInfoPanel && MarkerInfoPanel->IsVisible();
    if (bMarkerReady) RefreshTargetDistanceText();
    // 네모와 리드라인의 시작 시점이 다르므로 문자 복원 시계도 독립적으로 진행한다.
    if (bInfoReady)
    {
        if (bReusingCompletedLockOnEntry && !bTextRevealStarted)
        {
            const float GlyphEnd = GetGlyphAnimationEndTime(false);
            TextRevealElapsed = FMath::Max(GlyphEnd, HealthAppearBlinkDuration);
            for (const FTerTargetTextLine& Line : TextLines)
            {
                if (Line.Widget && !Line.bMarkerText)
                {
                    TextRevealElapsed = FMath::Max(TextRevealElapsed, GetTextRowDelay(Line) + GlyphEnd);
                }
            }
        }
        else if (bTextRevealStarted)
        {
            TextRevealElapsed += FMath::Max(0.0f, DeltaTime);
        }
        bTextRevealStarted = true;
    }
    if (bMarkerReady)
    {
        if (bMarkerTextStarted) MarkerTextElapsed += FMath::Max(0.0f, DeltaTime);
        bMarkerTextStarted = true;
    }
    const float Interval = FMath::Max(0.01f, TextShuffleInterval);
    if (ScrambleGlyphs.IsEmpty() || CachedScrambleCharacters != TextScrambleCharacters)
    {
        CachedScrambleCharacters = TextScrambleCharacters;
        ScrambleGlyphs = SplitTextCharacters(TextScrambleCharacters.IsEmpty()
            ? TEXT("?") : TextScrambleCharacters);
    }
    if (InfoKind == ETerTargetInfoKind::WholeTarget && TargetHealthPanel)
    {
        // 정보 생성 시계만 사용하여 HP 갱신이나 위치 이동이 점멸을 재시작하지 않게 한다.
        const float Progress = HealthAppearBlinkDuration > 0.0f
            ? FMath::Clamp(TextRevealElapsed / HealthAppearBlinkDuration, 0.0f, 1.0f) : 1.0f;
        const float Alpha = bInfoReady ? GetBlinkPulse(Progress) : 0.0f;
        if (TargetHealthPanel->GetRenderOpacity() != Alpha) TargetHealthPanel->SetRenderOpacity(Alpha);
    }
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
        const float Age = Elapsed - GetTextRowDelay(Line);
        const float DisappearAlpha = Line.bMarkerText
            ? GetScanInfoRowDisappearAlpha(Line.Row, Line.RevealSeed) : 1.0f;
        const float Duration = GetTextRevealDuration(Line.bMarkerText);
        Line.PaintAlpha = Age >= 0.0f ? DisappearAlpha : 0.0f;
        if (Age < 0.0f)
        {
            if (Line.Widget->GetRenderOpacity() != 0.0f) Line.Widget->SetRenderOpacity(0.0f);
            continue;
        }
        if (Duration <= 0.0f || Age >= Duration)
        {
            if (!Line.bFinalTextApplied)
            {
                Line.Widget->SetText(Line.FinalText);
                Line.bFinalTextApplied = true;
            }
        }
        else if (Step != LastStep)
        {
            PrepareGlyphCache(Line);
            Line.Widget->SetText(FText::FromString(MakeScrambledText(
                Line.OriginalGlyphs, Line.RestoreProgress, ScrambleGlyphs, Age / Duration)));
            Line.bFinalTextApplied = false;
        }
        const float GlyphEnd = GetGlyphAnimationEndTime(Line.bMarkerText);
        if (!Line.bGlyphAnimationComplete || Age < GlyphEnd) UpdateGlyphBlink(Line, Age);
        if (Line.bGlyphAnimationComplete && Line.Widget->GetRenderOpacity() != Line.PaintAlpha)
        {
            // 글자 복원이 완료돼도 행별 소멸 점멸은 끝까지 반영한다.
            Line.Widget->SetRenderOpacity(Line.PaintAlpha);
        }
    }
    if (bInfoReady) LastTextShuffleStep = InfoStep;
    if (bMarkerReady) LastMarkerTextShuffleStep = MarkerStep;
    if (bMarkerReady) UpdateScanInfoVisuals();
}

float UTerTargetInfoWidget::GetLineThickness() const
{
    return FMath::Max(0.01f, MarkerThickness);
}

float UTerTargetInfoWidget::GetLeaderThickness() const
{
    return FMath::Max(0.01f, LeaderThickness);
}

float UTerTargetInfoWidget::GetBlinkPulse(float Progress)
{
    return UTerUIEffectLibrary::GetBlinkPulse(Progress);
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
    if (!Parent)
    {
        return FVector2D(1.0, 1.0);
    }
    const FBox2D& ArmorBounds = Parent->ArmorReferenceScreenBounds.Get(Parent->ScreenBounds);
    const FVector2D Direction = ArmorBounds.bIsValid
        ? ScreenBounds.GetCenter() - ArmorBounds.GetCenter() : FVector2D::ZeroVector;
    // 타겟과 아머 중심이 같으면 기본 대각선 방향을 사용한다.
    return Direction.IsNearlyZero() ? FVector2D(1.0, 1.0)
        : FVector2D(FMath::Abs(Direction.X), FMath::Abs(Direction.Y));
}

FBox2D UTerTargetInfoWidget::GetLeaderStartBounds(float Scale) const
{
    const UTerArmorInfoWidget* Armor = Cast<UTerArmorInfoWidget>(this);
    if (!Armor) return ScreenBounds;
    // TerTargetCornerScanWidget::GetCornerBounds와 같은 규칙으로 실제 ㄱ자 위치를 구한다.
    const FMargin& Inset = Armor->CornerLineInsetRatio;
    const FMargin& LinePadding = Armor->CornerLinePadding;
    const double Factor = FMath::Clamp(MarkerExpansion, 0.0f, 1.0f) / FMath::Max(Scale, UE_SMALL_NUMBER);
    const FVector2D Size = ScreenBounds.GetSize();
    const FVector2D Min = ScreenBounds.Min + FVector2D(Size.X * Inset.Left, Size.Y * Inset.Top)
        - FVector2D(LinePadding.Left, LinePadding.Top) * Factor;
    const FVector2D Max = ScreenBounds.Max - FVector2D(Size.X * Inset.Right, Size.Y * Inset.Bottom)
        + FVector2D(LinePadding.Right, LinePadding.Bottom) * Factor;
    return Min.X < Max.X && Min.Y < Max.Y ? FBox2D(Min, Max) : ScreenBounds;
}

void UTerTargetInfoWidget::GetLeaderPoints(const FGeometry& Geometry, float DeltaTime,
    FVector2D& Start, FVector2D& Elbow, FVector2D& End, FVector2D& Connection)
{
    const FVector2D PanelMin = GetInfoPanelPosition(Geometry);
    if (GetScanSequence() && ParentHUD.IsValid())
    {
        BuildArmorLeaderRoute(PanelMin, InfoPanel->GetDesiredSize(), Start, Elbow, End, Connection);
        return;
    }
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
    // 렌더박스 중앙에서 연결점 방향으로 출발하고, 그려진 ㄱ자 영역 안쪽은 그리지 않는다.
    // 아머는 ㄱ자 여백·안쪽 비율이 렌더박스와 달라 같은 영역 경계에서 시작해야 마커에 붙는다.
    const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
    const FBox2D StartBounds = GetLeaderStartBounds(Scale);
    const FVector2D Direction = Connection - Center;
    double ExitTime = 1.0;
    for (int32 Axis = 0; Axis < 2; ++Axis)
    {
        if (FMath::Abs(Direction[Axis]) > UE_SMALL_NUMBER)
        {
            const double Edge = Direction[Axis] > 0.0 ? StartBounds.Max[Axis] : StartBounds.Min[Axis];
            ExitTime = FMath::Min(ExitTime, (Edge - Center[Axis]) / Direction[Axis]);
        }
    }
    Start = Center + Direction * FMath::Max(ExitTime, 0.0) * MarkerExpansion;
    const double Side = Connection.X >= Start.X ? 1.0 : -1.0;
    const double Width = FMath::Abs(Connection.X - Start.X);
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
    if (ArmorDockPhase == EArmorDockPhase::Docked || ArmorFocusPhase == EArmorFocusPhase::MovingOut
        || IsHealthInfoFixed() || IsInfoAttached() || bInfoFallback || !ScreenBounds.bIsValid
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
    const FTerTargetInfoScanSequence* Sequence = GetScanSequence();
    const bool bArmorSequence = Sequence && ParentHUD.IsValid();
    float Reveal = 1.0f;
    if (bArmorSequence && ArmorFocusPhase == EArmorFocusPhase::None)
    {
        ArmorLeaderDrawElapsed += FMath::Max(0.0f, DeltaTime);
        bArmorLeaderDrawn = ArmorLeaderDrawElapsed >= Sequence->ArmorLeaderDuration;
        Reveal = bArmorLeaderDrawn ? 1.0f : EvaluateScanProgress(Sequence->ArmorLeaderCurve.Get(),
            ArmorLeaderDrawElapsed / Sequence->ArmorLeaderDuration, true);
    }
    if (bArmorSequence && !IsArmorLeaderRouteClear(GetInfoPanelPosition(Geometry), InfoPanel->GetDesiredSize()))
    {
        bLeaderVisible = false;
        LeaderAlpha = 0.0f;
        return;
    }
    if (Reveal < 1.0f)
    {
        if (Reveal <= 0.0f)
        {
            bLeaderVisible = false;
            LeaderAlpha = 0.0f;
            return;
        }
        const double Diagonal = FVector2D::Distance(Start, Elbow);
        const double Horizontal = FVector2D::Distance(Elbow, End);
        const double Length = (Diagonal + Horizontal) * Reveal;
        if (Length < Diagonal)
        {
            Elbow = FMath::Lerp(Start, Elbow, Length / Diagonal);
            End = Elbow;
        }
        else if (Horizontal > UE_SMALL_NUMBER)
        {
            End = FMath::Lerp(Elbow, End, (Length - Diagonal) / Horizontal);
        }
    }
    const double PanelCenterX = GetInfoPanelPosition(Geometry).X
        + InfoPanel->GetDesiredSize().X * 0.5;
    const double LeaderSide = PanelCenterX >= ScreenBounds.GetCenter().X ? 1.0 : -1.0;
    // 패널이 있는 방향에 맞춰 각도를 검사하고 수직선은 표시한다.
    const bool bShouldShow = bArmorSequence || LeaderSide * (Connection.X - Start.X) >= 0.0;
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
    LeaderAlpha = bReusingCompletedLockOnEntry ? GoalAlpha : FMath::Lerp(LeaderStartAlpha, GoalAlpha, Progress) * Pulse;
    if (bArmorSequence && ArmorFocusPhase == EArmorFocusPhase::None)
    {
        // 파츠 아머의 리드라인은 깜빡이지 않고 본 쪽에서 패널까지 길이로만 뻗어 나간다.
        LeaderAlpha = bLeaderVisible ? 1.0f : 0.0f;
    }
    if (ArmorDockPhase == EArmorDockPhase::Moving)
    {
        LeaderAlpha = ArmorDockLeaderAlpha * (1.0f - GetArmorDockProgress());
    }
    if (LeaderMID)
    {
        const float Scale = FMath::Max(Geometry.Scale, UE_SMALL_NUMBER);
        const float Thickness = GetLeaderThickness();
        LeaderBounds += Start;
        LeaderBounds += Elbow;
        LeaderBounds += End;
        const FVector2D Margin((Thickness + 2.0f) / Scale);
        LeaderBounds = FBox2D(LeaderBounds.Min - Margin, LeaderBounds.Max + Margin);
        WriteLeaderMaterialParameters(Start, Elbow, End, Scale, Thickness);
    }
}

int32 UTerTargetInfoWidget::WriteLeaderMaterialParameters(const FVector2D& Start,
    const FVector2D& Bend, const FVector2D& End, float Scale, float Thickness)
{
    if (!LeaderMID) return 0;
    static const FName VectorNames[] = {
        TEXT("Size"), TEXT("StartPoint"), TEXT("BendPoint"), TEXT("EndPoint")};
    static const FName ThicknessName(TEXT("Thickness"));
    const FVector2D Points[] = {LeaderBounds.GetSize() * Scale,
        (Start - LeaderBounds.Min) * Scale, (Bend - LeaderBounds.Min) * Scale,
        (End - LeaderBounds.Min) * Scale};
    const bool bInitialize = !LeaderMaterialOutput.bWritten || LeaderMaterialOutput.Material != LeaderMID;
    int32 Writes = 0;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Points); ++Index)
    {
        const FLinearColor Value(Points[Index].X, Points[Index].Y, 0, 0);
        if (bInitialize || LeaderMaterialOutput.Vectors[Index] != Value)
        {
            LeaderMID->SetVectorParameterValue(VectorNames[Index], Value);
            LeaderMaterialOutput.Vectors[Index] = Value;
            ++Writes;
        }
    }
    if (bInitialize || LeaderMaterialOutput.Thickness != Thickness)
    {
        LeaderMID->SetScalarParameterValue(ThicknessName, Thickness);
        LeaderMaterialOutput.Thickness = Thickness;
        ++Writes;
    }
    LeaderMaterialOutput.Material = LeaderMID;
    LeaderMaterialOutput.bWritten = true;
    return Writes;
}

