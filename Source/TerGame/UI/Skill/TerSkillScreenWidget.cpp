#include "UI/Skill/TerSkillScreenWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/RetainerBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Currency/TerCurrencyComponent.h"
#include "GameFramework/PlayerState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Skill/TerSkillComponent.h"
#include "TerLogChannels.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/Skill/TerSkillDetailWidget.h"
#include "UI/Skill/TerSkillNodeWidget.h"
#include "UI/Skill/TerSkillTreeWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "Player/Input/TerUIInput.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Player/Tutorial/TerTutorialComponent.h"
#include "Player/Tutorial/TerTutorialTags.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/IInputProcessor.h"

namespace TerSkillScreenWidgetPrivate
{
    // --- F가 확인 키이기도 하면 SButton::OnKeyUp이 부모 화면까지 해제를 전달하지 않는다.
    class FLearnReleaseInputProcessor : public IInputProcessor
    {
    public:
        explicit FLearnReleaseInputProcessor(UTerSkillScreenWidget* InScreen) : Screen(InScreen)
        {
        }

        virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override
        {
        }

        virtual bool HandleKeyUpEvent(FSlateApplication&, const FKeyEvent& Event) override
        {
            UTerSkillScreenWidget* Owner = Screen.Get();
            return Owner && Owner->IsActivated() && Owner->HandleLearnKeyReleased(Event);
        }

    private:
        TWeakObjectPtr<UTerSkillScreenWidget> Screen;
    };
}

UTerSkillScreenWidget::UTerSkillScreenWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    InputConfig = ETerUIWidgetInputMode::Menu;
    bIsBackHandler = true;
}

void UTerSkillScreenWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    if (DetailBox)
    {
        DetailBox->SetWidthOverride(DetailPanelWidth);
    }
}

bool UTerSkillScreenWidget::NativeOnHandleBackAction()
{
    RequestSkillBack();
    return true;
}

void UTerSkillScreenWidget::NativeOnActivated()
{
    Super::NativeOnActivated();
    if (!LearnReleaseInputProcessor && FSlateApplication::IsInitialized())
    {
        LearnReleaseInputProcessor = MakeShared<TerSkillScreenWidgetPrivate::FLearnReleaseInputProcessor>(this);
        FSlateApplication::Get().RegisterInputPreProcessor(LearnReleaseInputProcessor, EInputPreProcessorType::PreEngine);
    }
    InitializeBackdrop();
    DetailSideNode.Reset();
    bTreeExitStarted = false;
    // --- 다시 열 때 닫기·설명창 상태를 초기화하고 여는 애니메이션을 재생한다.
    bClosing = false;
    bDetailShown = false;
    if (DetailBox)
    {
        DetailBox->SetVisibility(ESlateVisibility::Collapsed);
    }
    if (SkillDetail)
    {
        // --- 트리는 Pre Construct에서 첫 노드를 고르는데, 그 선택 메시지는 상세 패널이 듣기 전에 나간다.
        // --- 열 때마다 트리 선택을 상세 패널에 직접 맞춘다.
        SkillDetail->SetSkill(SkillTree ? SkillTree->GetSelectedNode() : nullptr);
    }
    // --- 화면이 재사용되거나 닫혀 있는 동안 스킬이 바뀌었을 수 있으므로 다시 읽는다.
    RefreshFromSkills();
    TerSkillUI::PlaySound(this, OpenSound);
    // --- 열 때는 항상 트리 전체 보기로 시작한다. 등장 연출은 화면 전환이 맡는다.
    if (SkillTree)
    {
        SkillTree->SetViewMode(ETerSkillTreeViewMode::Idle, true);
        // --- 트리 내용이 나타나기 시작할 때 연결선이 동시다발로 이어진다.
        SkillTree->PlayLineIntro(GetBackdropContentStart());
    }
    // --- 첫 프레임부터 전환 시작 상태로 그린다.
    TransitionTime = 0.0f;
    bTransitionPlaying = GetTransitionLength() > 0.0f;
    ApplyTransition(bTransitionPlaying ? 0.0f : GetTransitionLength());
    if (UGameplayMessageSubsystem::HasInstance(this))
    {
        GuideListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
            TerTutorialTags::Message_UIGuideChanged, this, &ThisClass::HandleGuideChanged);
    }
    RefreshGuideHighlights();
}

bool UTerSkillScreenWidget::IsClosing() const
{
    return bClosing;
}

void UTerSkillScreenWidget::RequestSkillBack()
{
    if (bClosing)
    {
        return;
    }
    // --- Focus에서는 전체 보기로 돌아가고, 전체 보기에서는 화면을 닫는다.
    if (SkillTree && SkillTree->GetViewMode() == ETerSkillTreeViewMode::Focus)
    {
        if (SkillDetail)
        {
            SkillDetail->ResetHold();
        }
        SkillTree->SetViewMode(ETerSkillTreeViewMode::Idle);
        return;
    }
    CloseScreen();
}

void UTerSkillScreenWidget::CloseScreen()
{
    const APlayerState* PlayerState = GetOwningPlayerState();
    const UTerTutorialComponent* Tutorial = PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr;
    if (bClosing || (Tutorial && !Tutorial->CanCloseScreen()))
    {
        return;
    }
    if (SkillDetail)
    {
        SkillDetail->ResetHold();
    }
    TerSkillUI::PlaySound(this, CloseSound);
    CloseContentOpacity = ViewportOverlay ? ViewportOverlay->GetRenderOpacity() : 1.0f;
    bTreeExitStarted = false;
    // --- 지금 진행된 지점부터 전환을 거꾸로 재생하고, 0에 닿으면 닫는다(TickTransition).
    bClosing = true;
    bTransitionPlaying = true;
    OnCloseStarted();
}

void UTerSkillScreenWidget::SetDetailShown(const bool bShown)
{
    if (!DetailBox || bDetailShown == bShown)
    {
        return;
    }
    bDetailShown = bShown;
    if (bShown)
    {
        if (DetailHideAnim)
        {
            StopAnimation(DetailHideAnim);
        }
        DetailBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        if (DetailShowAnim)
        {
            PlayAnimation(DetailShowAnim);
        }
    }
    else if (DetailHideAnim)
    {
        // --- 숨김 애니메이션이 끝나면 HandleDetailHideAnimFinished에서 접는다.
        if (DetailShowAnim)
        {
            StopAnimation(DetailShowAnim);
        }
        PlayAnimation(DetailHideAnim);
    }
    else
    {
        DetailBox->SetVisibility(ESlateVisibility::Collapsed);
    }
    OnDetailVisibilityChanged(bShown);
}

void UTerSkillScreenWidget::HandleDetailHideAnimFinished()
{
    // --- 숨기는 도중 다시 나타나기로 바뀌었으면 접지 않는다.
    if (!bDetailShown && DetailBox)
    {
        DetailBox->SetVisibility(ESlateVisibility::Collapsed);
    }
}

FReply UTerSkillScreenWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    // --- 닫기 애니메이션 중에는 모든 키 입력을 막는다.
    if (bClosing)
    {
        return FReply::Handled();
    }
    // --- 인벤토리와 같이 Menu 입력에서는 화면이 닫기 키를 직접 처리해 일시정지 메뉴가 같이 열리지 않게 한다.
    const FKey Key = Event.GetKey();
    const ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>();
    const bool bRestMenuKey = Controller && Controller->IsRestMenuOpen()
        && TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Menu, Key);
    if (bRestMenuKey || (!Event.IsRepeat() && TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Back, Key)))
    {
        if (!Event.IsRepeat())
        {
            RequestSkillBack();
        }
        return FReply::Handled();
    }
    // --- 키보드·패드 모두 UI Confirm의 현재 매핑으로 습득한다. 전체 보기에서는 기존 노드 선택에 맡긴다.
    if (SkillTree && SkillTree->GetViewMode() == ETerSkillTreeViewMode::Focus
        && TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Confirm, Key))
    {
        if (!Event.IsRepeat() && !ActiveLearnKey.IsValid() && SkillTree && SkillDetail && SkillTree->GetViewMode() == ETerSkillTreeViewMode::Focus
            && SkillDetail->GetSkillNode() == SkillTree->GetSelectedNode())
        {
            SkillDetail->BeginHold();
            ActiveLearnKey = Key;
            ActiveLearnUserIndex = Event.GetUserIndex();
        }
        return FReply::Handled();
    }
    // --- 전체 보기에서 방향 입력은 노드를 옮기지 않고 현재 노드로 확대만 한다.
    if (SkillTree && SkillTree->GetViewMode() == ETerSkillTreeViewMode::Idle && SkillTree->GetSelectedNode()
        && TerUIInput::GetDirection(*this, Key) != EUINavigation::Invalid)
    {
        SkillTree->SetViewMode(ETerSkillTreeViewMode::Focus);
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

FReply UTerSkillScreenWidget::NativeOnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event)
{
    // --- 스틱 방향도 키 방향과 같이 전체 보기에서는 확대만 한다. 스틱 판정은 Slate 내비게이션 설정을 따른다.
    if (!bClosing && SkillTree && SkillTree->GetViewMode() == ETerSkillTreeViewMode::Idle && SkillTree->GetSelectedNode()
        && FSlateApplication::Get().GetNavigationDirectionFromAnalog(Event) != EUINavigation::Invalid)
    {
        SkillTree->SetViewMode(ETerSkillTreeViewMode::Focus);
        return FReply::Handled();
    }
    return Super::NativeOnAnalogValueChanged(Geometry, Event);
}

void UTerSkillScreenWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (CloseButton)
    {
        CloseButton->OnClicked.AddDynamic(this, &ThisClass::CloseScreen);
    }
    if (DetailHideAnim)
    {
        FWidgetAnimationDynamicEvent HideFinished;
        HideFinished.BindDynamic(this, &ThisClass::HandleDetailHideAnimFinished);
        BindToAnimationFinished(DetailHideAnim, HideFinished);
    }
    if (SkillTree)
    {
        SkillTree->OnSkillNodeSelected.AddDynamic(this, &ThisClass::HandleNodeSelected);
        SkillTree->OnSkillNodePressed.AddDynamic(this, &ThisClass::HandleNodePressed);
        SkillTree->OnSkillNodeReleased.AddDynamic(this, &ThisClass::HandleNodeReleased);
        SkillTree->OnLineReachedNode.AddDynamic(this, &ThisClass::HandleLineReachedNode);
    }
    if (SkillDetail)
    {
        SkillDetail->OnLearnRequested.AddDynamic(this, &ThisClass::HandleLearnRequested);
        SkillDetail->OnHoldProgressChanged.AddDynamic(this, &ThisClass::HandleHoldProgressChanged);
    }
}

void UTerSkillScreenWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (!LearnSpinSpeedCurve.IsNull() && !LearnSpinCurveLoadHandle)
    {
        LearnSpinCurveLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(LearnSpinSpeedCurve.ToSoftObjectPath());
    }
    if (UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this))
    {
        Currency->OnNuxChanged.AddUniqueDynamic(this, &ThisClass::HandleNuxChanged);
    }
    if (UTerSkillComponent* Skills = GetOwningPlayerState() ? GetOwningPlayerState()->FindComponentByClass<UTerSkillComponent>() : nullptr)
    {
        Skills->OnSkillsChanged.Remove(SkillsChangedHandle);
        SkillsChangedHandle = Skills->OnSkillsChanged.AddUObject(this, &ThisClass::HandleSkillsChanged);
    }
    RefreshNuxText();
}

void UTerSkillScreenWidget::NativeDestruct()
{
    GuideListener.Unregister();
    const APlayerState* PlayerState = GetOwningPlayerState();
    if (UTerTutorialComponent* Tutorial = PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr)
    {
        Tutorial->NotifyScreenClosed(TerMenuAccessTags::Screen_SkillTree);
    }

    UGameInstance* GameInstance = GetGameInstance();
    if (UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr)
    {
        Manager->ForgetExtensionWidget(this);
    }

    UnregisterLearnReleaseInput();
    if (UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this))
    {
        Currency->OnNuxChanged.RemoveDynamic(this, &ThisClass::HandleNuxChanged);
    }
    if (UTerSkillComponent* Skills = GetOwningPlayerState() ? GetOwningPlayerState()->FindComponentByClass<UTerSkillComponent>() : nullptr)
    {
        Skills->OnSkillsChanged.Remove(SkillsChangedHandle);
    }
    SkillsChangedHandle.Reset();
    if (SkillTree)
    {
        SkillTree->StopLinePresentation();
    }
    RestoreBackdrop();
    if (LearnSpinCurveLoadHandle)
    {
        LearnSpinCurveLoadHandle->CancelHandle();
        LearnSpinCurveLoadHandle.Reset();
    }
    Super::NativeDestruct();
}

void UTerSkillScreenWidget::HandleNuxChanged(int32 OldNux, int32 NewNux)
{
    RefreshNuxText();
}

void UTerSkillScreenWidget::RefreshNuxText()
{
    if (!NuxText)
    {
        return;
    }
    const UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this);
    NuxText->SetText(FText::Format(NuxFormat, FText::AsNumber(Currency ? Currency->GetNux() : 0)));
}

FReply UTerSkillScreenWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    // --- 노드·버튼이 처리하지 않은 클릭(빈 곳)은 여기서 소비하고 포커스를 선택 노드에 둔다.
    const UWidget* Target = SkillTree ? SkillTree->GetNavigationFocusTarget() : nullptr;
    const TSharedPtr<SWidget> TargetWidget = Target ? Target->GetCachedWidget() : nullptr;
    if (!bClosing && TargetWidget)
    {
        return FReply::Handled().SetUserFocus(TargetWidget.ToSharedRef(), EFocusCause::SetDirectly);
    }
    return FReply::Handled();
}

void UTerSkillScreenWidget::RestoreTreeFocus()
{
    // --- 화면 안(설명창 버튼 포함)에 포커스가 있으면 건드리지 않는다. 비용 버튼을 누르는 중에 포커스를 옮기면 길게 누르기가 끊긴다.
    if (bClosing || !IsActivated() || !SkillTree || HasFocusedDescendants() || HasAnyUserFocus())
    {
        return;
    }
    if (UWidget* Target = SkillTree->GetNavigationFocusTarget())
    {
        Target->SetFocus();
    }
}

void UTerSkillScreenWidget::NativeOnDeactivated()
{
    GuideListener.Unregister();
    RefreshGuideHighlights();
    UnregisterLearnReleaseInput();
    // --- 다른 UI로 넘어가거나 강제로 닫혀도 진행 중이던 길게 누르기를 취소한다.
    if (SkillDetail)
    {
        SkillDetail->ResetHold();
    }
    bClosing = false;
    bTransitionPlaying = false;
    RestoreBackdrop();
    if (SkillTree)
    {
        SkillTree->StopLinePresentation();
    }
    bTreeExitStarted = false;
    Super::NativeOnDeactivated();
}

void UTerSkillScreenWidget::HandleSkillsChanged()
{
    if (!LearningSkillTag.IsValid())
    {
        RefreshFromSkills();
        return;
    }

    // LearnSkill broadcasts after committing the skill and before it captures the autosave.
    const APlayerState* PlayerState = GetOwningPlayerState();
    if (UTerTutorialComponent* Tutorial = PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr)
    {
        Tutorial->NotifyUIActionPerformed(TerMenuAccessTags::Action_SkillLearn, LearningSkillTag.GetTagName());
    }
}

void UTerSkillScreenWidget::RefreshFromSkills()
{
    if (SkillTree)
    {
        SkillTree->RefreshSkillStates();
    }
    if (SkillDetail)
    {
        SkillDetail->Refresh();
    }
}

void UTerSkillScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    // --- 포커스가 화면 밖(게임 뷰포트 등)으로 빠지면 다음 프레임에 선택 노드로 되돌려 패드·키보드 이동을 유지한다.
    RestoreTreeFocus();
    TickTransition(InDeltaTime);
    UpdateDetailPlacement();
    UpdateBackgroundParallax();
    UpdateLogoProjection();
    TickLearnSpin(InDeltaTime);
}

void UTerSkillScreenWidget::UpdateBackgroundParallax()
{
    static const FName ViewZoomName(TEXT("ViewZoom"));
    static const FName CameraDepthName(TEXT("CameraDepth"));
    static const FName EyeHorizontalName(TEXT("EyeHorizontal"));
    static const FName EyeHeightName(TEXT("EyeHeight"));
    if (!SkillTree || !GetBackgroundMID())
    {
        return;
    }
    static const FName ViewCenterXName(TEXT("ViewCenterX"));
    static const FName ViewCenterYName(TEXT("ViewCenterY"));
    FVector2D Shift;
    float ZoomRatio = 1.0f;
    SkillTree->GetViewShift(Shift, ZoomRatio);
    const float SafeRatio = FMath::Max(ZoomRatio, 0.01f);
    // --- 트리 고정: Idle 화면의 점이 트리와 똑같이 확대·이동하도록 배경 2D 화면을 맞춘다.
    // --- 배경 로컬 좌표에서 지금 위치 = Idle 위치 × Scale + Move 이면, 머티리얼의 ViewZoom = Base × Scale,
    // --- ViewCenter = Base + ((0.5 - Move / 배경 크기) / Scale - 0.5) / Base ViewZoom 이다.
    float ViewZoom = BaseViewZoom;
    FVector2D ViewCenter = BaseViewCenter;
    float MapScale = 1.0f;
    FVector2D MapMove = FVector2D::ZeroVector;
    const FGeometry& GridGeometry = Background_Grid->GetCachedGeometry();
    const FVector2D GridSize = GridGeometry.GetLocalSize();
    if (bLockBackgroundToTree && GridSize.X > 0.0 && GridSize.Y > 0.0 && SkillTree->GetViewMapping(MapScale, MapMove))
    {
        // --- 트리 로컬 원점이 배경 로컬에서 놓인 곳(d). 배경 로컬 이동 = Move + d - d × Scale.
        const FVector2D TreeOrigin = GridGeometry.AbsoluteToLocal(SkillTree->GetCachedGeometry().LocalToAbsolute(FVector2D::ZeroVector));
        const FVector2D GridMove = (MapMove + TreeOrigin - TreeOrigin * MapScale) / GridSize;
        ViewZoom = BaseViewZoom * MapScale;
        ViewCenter = BaseViewCenter + ((FVector2D(0.5) - GridMove) / MapScale - FVector2D(0.5)) / FMath::Max(BaseViewZoom, 0.01f);
    }
    // --- 값이 바뀐 프레임에만 머티리얼을 갱신한다.
    if (Shift.Equals(LastBackgroundShift, 0.0001) && FMath::IsNearlyEqual(ZoomRatio, LastBackgroundZoomRatio, 0.0001f)
        && ViewCenter.Equals(LastBackgroundCenter, 0.00001))
    {
        return;
    }
    LastBackgroundShift = Shift;
    LastBackgroundZoomRatio = ZoomRatio;
    LastBackgroundCenter = ViewCenter;
    BackgroundMID->SetScalarParameterValue(ViewZoomName, ViewZoom);
    BackgroundMID->SetScalarParameterValue(ViewCenterXName, static_cast<float>(ViewCenter.X));
    BackgroundMID->SetScalarParameterValue(ViewCenterYName, static_cast<float>(ViewCenter.Y));
    BackgroundMID->SetScalarParameterValue(CameraDepthName, BaseCameraDepth + FMath::Log2(SafeRatio) * BackgroundZoomDolly);
    // --- 화면 아래가 +인 이동을 눈 높이(위가 +)로 바꾼다.
    BackgroundMID->SetScalarParameterValue(EyeHorizontalName, BaseEyeHorizontal + static_cast<float>(Shift.X) * BackgroundPanEye.X);
    BackgroundMID->SetScalarParameterValue(EyeHeightName, BaseEyeHeight - static_cast<float>(Shift.Y) * BackgroundPanEye.Y);
}

void UTerSkillScreenWidget::UpdateLogoProjection()
{
    if (!LogoProjection || !BackgroundMID || !Background_Grid)
    {
        return;
    }
    UUserWidget* Artwork = Cast<UUserWidget>(LogoProjection->GetContent());
    if (LogoArtworkCache.Get() != Artwork || !LogoProjectedLayersCache.IsValid()
        || LogoProjectedLayersCache->GetFName() != LogoProjectionRetainerName)
    {
        LogoProjectedLayersCache = Artwork ? Cast<URetainerBox>(Artwork->GetWidgetFromName(LogoProjectionRetainerName)) : nullptr;
    }
    URetainerBox* Projected = LogoProjectedLayersCache.Get();
    if (!Projected)
    {
        return;
    }
    UMaterialInstanceDynamic* Material = Projected->GetEffectMaterial();
    if (!Material)
    {
        return;
    }
    const FGeometry& GridGeometry = Background_Grid->GetCachedGeometry();
    const FGeometry& SourceGeometry = Projected->GetCachedGeometry();
    const FVector2D GridSize = GridGeometry.GetLocalSize();
    const FVector2D SourceSize = SourceGeometry.GetLocalSize();
    if (GridSize.X <= 0.0 || GridSize.Y <= 0.0 || SourceSize.X <= 0.0 || SourceSize.Y <= 0.0)
    {
        return;
    }
    if (LogoArtworkCache.Get() != Artwork || !LogoRingImageCache.IsValid() || LogoRingImageCache->GetFName() != LogoReferenceRingName)
    {
        LogoArtworkCache = Artwork;
        LogoRingImageCache = Cast<UImage>(Artwork->GetWidgetFromName(LogoReferenceRingName));
    }
    const UImage* RingImage = LogoRingImageCache.Get();
    if (!RingImage)
    {
        return;
    }
    const UMaterialInterface* RingMaterial = Cast<UMaterialInterface>(RingImage->GetBrush().GetResourceObject());
    float Radius = 0.0f;
    FLinearColor LayerSize;
    if (!RingMaterial || !RingMaterial->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Radius")), Radius)
        || !RingMaterial->GetVectorParameterValue(FMaterialParameterInfo(TEXT("LayerSize")), LayerSize)
        || LayerSize.R <= 0.0f || LayerSize.G <= 0.0f)
    {
        return;
    }
    const FGeometry& RingGeometry = RingImage->GetCachedGeometry();
    const FVector2D RingSize = RingGeometry.GetLocalSize();
    const FVector2D CenterLocal = SourceGeometry.AbsoluteToLocal(RingGeometry.LocalToAbsolute(RingSize * 0.5));
    const FVector2D RadiusXLocal = SourceGeometry.AbsoluteToLocal(RingGeometry.LocalToAbsolute(RingSize * 0.5 + FVector2D(Radius / LayerSize.R * RingSize.X, 0.0)));
    const FVector2D RadiusYLocal = SourceGeometry.AbsoluteToLocal(RingGeometry.LocalToAbsolute(RingSize * 0.5 + FVector2D(0.0, Radius / LayerSize.G * RingSize.Y)));
    const FVector2D ViewMin = GridGeometry.AbsoluteToLocal(SourceGeometry.LocalToAbsolute(FVector2D::ZeroVector)) / GridSize;
    const FVector2D ViewMax = GridGeometry.AbsoluteToLocal(SourceGeometry.LocalToAbsolute(SourceSize)) / GridSize;
    static const FName Parameters[] =
    {
        TEXT("ViewZoom"), TEXT("ViewCenterX"), TEXT("ViewCenterY"), TEXT("CameraDepth"),
        TEXT("FOV"), TEXT("EyeHorizontal"), TEXT("EyeHeight"), TEXT("LookAhead"), TEXT("LensDistortion"), TEXT("RingSpacing"), TEXT("RingCount"),
        TEXT("ProjectionStrength"), TEXT("RingIndex"), TEXT("ReferenceCenterX"), TEXT("ReferenceCenterY"), TEXT("ReferenceRadiusX"), TEXT("ReferenceRadiusY"),
        TEXT("ViewportMinX"), TEXT("ViewportMinY"), TEXT("ViewportSizeX"), TEXT("ViewportSizeY"), TEXT("ScreenAspect"), TEXT("OffsetX"), TEXT("OffsetY")
    };
    float Values[UE_ARRAY_COUNT(Parameters)];
    for (int32 Index = 0; Index < 11; ++Index)
    {
        Values[Index] = BackgroundMID->K2_GetScalarParameterValue(Parameters[Index]);
    }
    Values[1] = static_cast<float>(BaseViewCenter.X + (Values[1] - BaseViewCenter.X) * LogoProjectionMovementScale.X);
    Values[2] = static_cast<float>(BaseViewCenter.Y + (Values[2] - BaseViewCenter.Y) * LogoProjectionMovementScale.Y);
    Values[11] = FMath::Clamp(LogoProjectionStrength, 0.0f, 1.0f);
    Values[12] = static_cast<float>(LogoProjectionRingIndex);
    Values[13] = static_cast<float>(CenterLocal.X / SourceSize.X);
    Values[14] = static_cast<float>(CenterLocal.Y / SourceSize.Y);
    Values[15] = static_cast<float>((RadiusXLocal - CenterLocal).Size() / SourceSize.X);
    Values[16] = static_cast<float>((RadiusYLocal - CenterLocal).Size() / SourceSize.Y);
    Values[17] = static_cast<float>(ViewMin.X);
    Values[18] = static_cast<float>(ViewMin.Y);
    Values[19] = static_cast<float>(ViewMax.X - ViewMin.X);
    Values[20] = static_cast<float>(ViewMax.Y - ViewMin.Y);
    Values[21] = static_cast<float>(GridSize.X / GridSize.Y);
    Values[22] = static_cast<float>(LogoProjectionOffset.X / SourceSize.X);
    Values[23] = static_cast<float>(LogoProjectionOffset.Y / SourceSize.Y);
    const int32 ParameterCount = static_cast<int32>(UE_ARRAY_COUNT(Parameters));
    if (LogoProjectionMID.Get() != Material || AppliedLogoProjectionValues.Num() != ParameterCount)
    {
        LogoProjectionMID = Material;
        AppliedLogoProjectionValues.Init(TNumericLimits<float>::Max(), ParameterCount);
    }
    for (int32 Index = 0; Index < ParameterCount; ++Index)
    {
        if (Values[Index] != AppliedLogoProjectionValues[Index])
        {
            Material->SetScalarParameterValue(Parameters[Index], Values[Index]);
            AppliedLogoProjectionValues[Index] = Values[Index];
        }
    }
}

UMaterialInstanceDynamic* UTerSkillScreenWidget::GetBackgroundMID()
{
    if (!BackgroundMID && Background_Grid && !IsDesignTime())
    {
        // --- 처음 한 번 인스턴스 값을 Idle 기준으로 읽어 둔다.
        BackgroundMID = Background_Grid->GetDynamicMaterial();
        if (BackgroundMID)
        {
            BaseViewZoom = BackgroundMID->K2_GetScalarParameterValue(TEXT("ViewZoom"));
            BaseViewCenter = FVector2D(BackgroundMID->K2_GetScalarParameterValue(TEXT("ViewCenterX")),
                BackgroundMID->K2_GetScalarParameterValue(TEXT("ViewCenterY")));
            BaseCameraDepth = BackgroundMID->K2_GetScalarParameterValue(TEXT("CameraDepth"));
            BaseEyeHorizontal = BackgroundMID->K2_GetScalarParameterValue(TEXT("EyeHorizontal"));
            BaseEyeHeight = BackgroundMID->K2_GetScalarParameterValue(TEXT("EyeHeight"));
        }
    }
    return BackgroundMID;
}

UWidget* UTerSkillScreenWidget::NativeGetDesiredFocusTarget() const
{
    return SkillTree ? SkillTree->GetNavigationFocusTarget() : nullptr;
}

void UTerSkillScreenWidget::HandleNodeSelected(UTerSkillNodeWidget* Node)
{
    if (!SkillDetail)
    {
        return;
    }
    if (UGameplayMessageSubsystem::HasInstance(this))
    {
        FTerSkillDetailSelectionMessage Message;
        Message.Target = SkillDetail.Get();
        Message.Node = Node;
        UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerSkillUIMessages::DetailSelectionChanged, Message);
    }
    else
    {
        SkillDetail->SetSkill(Node);
    }
}

void UTerSkillScreenWidget::HandleGuideChanged(FGameplayTag, const FTerUIGuideChangedMessage& Message)
{
    if (Message.PlayerState != GetOwningPlayerState())
    {
        return;
    }
    if (SkillDetail)
    {
        SkillDetail->Refresh();
    }
    RefreshGuideHighlights();
}

void UTerSkillScreenWidget::RefreshGuideHighlights()
{
    if (!SkillTree)
    {
        return;
    }

    const APlayerState* PlayerState = GetOwningPlayerState();
    const UTerTutorialComponent* Tutorial = IsActivated() && PlayerState
        ? PlayerState->FindComponentByClass<UTerTutorialComponent>()
        : nullptr;
    SkillTree->ForEachSkillNode([Tutorial](UTerSkillNodeWidget& Node)
    {
        const bool bHighlighted = IsValid(Tutorial) && Tutorial->IsUIActionHighlighted(
            TerMenuAccessTags::Action_SkillLearn, Node.SkillTag.GetTagName());
        Node.SetGuideHighlighted(bHighlighted);
    });
}

FReply UTerSkillScreenWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
    if (HandleLearnKeyReleased(InKeyEvent))
    {
        return FReply::Handled();
    }
    return Super::NativeOnKeyUp(InGeometry, InKeyEvent);
}

bool UTerSkillScreenWidget::HandleLearnKeyReleased(const FKeyEvent& Event)
{
    if (!ActiveLearnKey.IsValid() || Event.GetKey() != ActiveLearnKey || Event.GetUserIndex() != ActiveLearnUserIndex)
    {
        return false;
    }
    ActiveLearnKey = FKey();
    ActiveLearnUserIndex = INDEX_NONE;
    if (SkillDetail)
    {
        // --- 즉시 초기화하지 않고 기존 복귀 커브로 진행 바·키 힌트·연결선을 0까지 되돌린다.
        SkillDetail->EndHold();
    }
    return true;
}

void UTerSkillScreenWidget::UnregisterLearnReleaseInput()
{
    if (LearnReleaseInputProcessor && FSlateApplication::IsInitialized())
    {
        FSlateApplication::Get().UnregisterInputPreProcessor(LearnReleaseInputProcessor);
    }
    LearnReleaseInputProcessor.Reset();
    ActiveLearnKey = FKey();
    ActiveLearnUserIndex = INDEX_NONE;
}

void UTerSkillScreenWidget::HandleNodePressed(UTerSkillNodeWidget* Node)
{
    // --- 노드 버튼의 패드 확인 경로를 유지한다. Focus 상태의 Confirm 키 홀드는 PreviewKeyDown이 먼저 처리한다.
    if (SkillDetail && SkillDetail->GetSkillNode() == Node
        && TerUIKeyIcons::GetInputType(GetOwningLocalPlayer()) == ECommonInputType::Gamepad)
    {
        SkillDetail->BeginHold();
    }
}

void UTerSkillScreenWidget::HandleLineReachedNode(UTerSkillNodeWidget* Node)
{
    if (SkillDetail && SkillDetail->GetSkillNode() == Node)
    {
        SkillDetail->Refresh();
    }
}

void UTerSkillScreenWidget::HandleNodeReleased(UTerSkillNodeWidget* Node)
{
    if (SkillDetail)
    {
        SkillDetail->EndHold();
    }
}

void UTerSkillScreenWidget::HandleHoldProgressChanged(UTerSkillNodeWidget* Node, float Progress)
{
    if (SkillTree)
    {
        SkillTree->SetLearnHoldProgress(Node, Progress);
    }
}

UWidget* UTerSkillScreenWidget::FindGuideTarget(FName TargetId) const
{
    const FGameplayTag SkillTag = FGameplayTag::RequestGameplayTag(TargetId, false);
    return SkillTree && SkillTag.IsValid() ? SkillTree->FindNodeBySkillTag(SkillTag) : nullptr;
}

void UTerSkillScreenWidget::HandleLearnRequested(UTerSkillNodeWidget* Node)
{
    if (!Node)
    {
        return;
    }
    const APlayerState* PlayerState = GetOwningPlayerState();
    const UTerTutorialComponent* Tutorial = PlayerState ? PlayerState->FindComponentByClass<UTerTutorialComponent>() : nullptr;
    if (Tutorial && !Tutorial->IsUIActionAllowed(TerMenuAccessTags::Action_SkillLearn, Node->SkillTag.GetTagName()))
    {
        return;
    }
    // --- 휴식처 밖에서 연 화면은 확인 전용이다. 상세 패널이 먼저 막지만 요청 경로에서도 다시 확인한다.
    const ATerPlayerController* Controller = GetOwningPlayer<ATerPlayerController>();
    if (!Controller || !Controller->CanLearnSkills())
    {
        return;
    }
    UTerSkillComponent* Skills = PlayerState ? PlayerState->FindComponentByClass<UTerSkillComponent>() : nullptr;
    FString Error = TEXT("Skill component unavailable.");
    bool bSaveRequested = false;
    // --- 트리 연결(부모 습득)은 UI에만 있으므로 상세 패널의 '배울 수 있음' 검사를 거친 요청만 여기 온다.
    bool bLearned = false;
    {
        // --- 직접 습득은 아래 습득 연출 경로로 갱신하므로 변경 알림은 무시한다.
        TGuardValue<FGameplayTag> LearningGuard(LearningSkillTag, Node->SkillTag);
        bLearned = Skills && Skills->LearnSkill(Node->SkillTag, bSaveRequested, Error);
    }
    if (!bLearned)
    {
        UE_LOG(LogTer, Warning, TEXT("SkillScreen: could not learn %s: %s"), *Node->SkillTag.ToString(), *Error);
        TerSkillUI::PlaySound(this, LearnFailSound);
        OnSkillLearnFailed(Node, Error);
        if (SkillDetail)
        {
            SkillDetail->EndHold();
        }
        return;
    }
    // --- 선이 차오르는 연출이 끝나면 노드 상태가 바뀌고, 그때 상세 패널도 갱신한다(HandleLineReachedNode).
    if (SkillDetail && SkillDetail->GetSkillNode() == Node)
    {
        SkillDetail->PlayLearnHintCompletion();
    }
    if (SkillTree)
    {
        SkillTree->RefreshSkillStates(true);
    }
    if (SkillDetail)
    {
        SkillDetail->EndHold();
        // --- 부모가 없는 노드는 들어오는 선이 없어 바로 상태가 바뀐다.
        if (Node->GetState() == ETerSkillNodeState::Learned)
        {
            SkillDetail->Refresh();
        }
    }
    StartLearnSpin();
    TerSkillUI::PlaySound(this, LearnSuccessSound);
    OnSkillLearned(Node);
}
