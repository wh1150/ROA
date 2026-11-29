#include "UI/Grab/TerGrabMashWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Curves/CurveFloat.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MVVMSubsystem.h"
#include "QTE/TerQTETags.h"
#include "QTE/TerQTETypes.h"
#include "UI/Foundation/TerHUDAnimationLibrary.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/Grab/TerGrabMashViewModel.h"
#include "View/MVVMView.h"

namespace TerGrabMashAnimation
{
	float NormalizedTime(float Age, float Duration)
	{
		return Duration > 0.0f ? FMath::Clamp(Age / Duration, 0.0f, 1.0f) : (Age >= 0.0f ? 1.0f : 0.0f);
	}

	float EvaluateCurve(const UCurveFloat* Curve, float Progress, float DefaultValue)
	{
		return Curve && Curve->FloatCurve.GetNumKeys() > 0
			? FMath::Clamp(Curve->GetFloatValue(Progress), 0.0f, 1.0f) : DefaultValue;
	}
}

// --- 위젯 수명 주기 -----------------------------

TSharedRef<SWidget> UTerGrabMashWidget::RebuildWidget()
{
	// Default layout when no widget blueprint supplies one: centred near the bottom of the screen.
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UOverlay* Screen = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Screen"));
		WidgetTree->RootWidget = Screen;
		Root = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Root"));
		if (UOverlaySlot* S = Screen->AddChildToOverlay(Root))
		{
			S->SetHorizontalAlignment(HAlign_Center);
			S->SetVerticalAlignment(VAlign_Bottom);
			S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 220.0f));
		}
		PromptText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PromptText"));
		PromptText->SetText(FText::FromString(TEXT("E 연타!")));   // "E 연타!"
		FSlateFontInfo Font = PromptText->GetFont();
		Font.Size = 30;
		PromptText->SetFont(Font);
		PromptText->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(PromptText))
		{
			S->SetHorizontalAlignment(HAlign_Center);
			S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		}
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("GaugeSize"));
		Size->SetWidthOverride(440.0f);
		Size->SetHeightOverride(22.0f);
		GaugeBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("GaugeBar"));
		GaugeBar->SetFillColorAndOpacity(FLinearColor(1.0f, 0.62f, 0.12f));
		GaugeBar->SetPercent(0.0f);
		Size->AddChild(GaugeBar);
		if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(Size)) { S->SetHorizontalAlignment(HAlign_Center); }
	}
	return Super::RebuildWidget();
}

void UTerGrabMashWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (!GrabMashViewModel)
	{
		GrabMashViewModel = NewObject<UTerGrabMashViewModel>(this);
	}
	if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(this))
	{
		TScriptInterface<INotifyFieldValueChanged> Source;
		Source.SetObject(GrabMashViewModel.Get());
		Source.SetInterface(GrabMashViewModel.Get());
		// Manual 소스 이름은 WBP_GrabMashGauge의 Viewmodels 항목과 일치해야 한다.
		static const FName ViewModelSourceName(TEXT("TerGrabMashViewModel"));
		View->SetViewModel(ViewModelSourceName, Source);
	}
	if (WBP_KeyHint)
	{
		WBP_KeyHint->SetInputAction(nullptr);
		WBP_KeyHint->SetHint(ETerUIKeyHint::AuxiliaryInteract);
	}
	BossPresentation.Initialize(GrabBossGauge, GrabBossGaugeAnchor);
	PlayerPresentation.Initialize(GrabPlayerGauge, GrabPlayerGaugeAnchor);
	BossPresentation.PrepareLabel(TextDecodeCharacters);
	PlayerPresentation.PrepareLabel(TextDecodeCharacters);
	RequestAppearanceCurves();
	ResetGauge();

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		GaugeListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerQTETags::UI_GrabMashGauge, this, &ThisClass::HandleGaugeMessage);
	}
}

void UTerGrabMashWidget::NativeDestruct()
{
	GaugeListener.Unregister();
	ResetGauge();
	if (AppearanceCurveLoadHandle)
	{
		AppearanceCurveLoadHandle->CancelHandle();
		AppearanceCurveLoadHandle.Reset();
	}
	Super::NativeDestruct();
}

void UTerGrabMashWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!ActiveSessionId.IsValid())
	{
		return;
	}

	const float AnimationDelta = bUseWorldTimeForAnimation
		? UTerHUDAnimationLibrary::GetHUDDeltaSeconds(this) : InDeltaTime;
	if (AnimationDelta > 0.0f)
	{
		UpdateAppearance(AnimationDelta);
	}
	if (!ActiveSessionId.IsValid())
	{
		return;
	}

	if (!BossGaugeBoneOrSocket.IsNone() || !PlayerGaugeBoneOrSocket.IsNone())
	{
		if (APlayerController* Player = GetOwningPlayer())
		{
			const FGeometry ScreenGeometry = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(Player);
			BossPresentation.UpdateAnchor(GrabBossGaugeAnchor, *Player, ScreenGeometry, BossGaugeBoneOrSocket);
			PlayerPresentation.UpdateAnchor(GrabPlayerGaugeAnchor, *Player, ScreenGeometry, PlayerGaugeBoneOrSocket);
		}
	}

	if (PulseAlpha <= 0.0f || !Root || AnimationDelta <= 0.0f) { return; }
	PulseAlpha = FMath::Max(0.0f, PulseAlpha - AnimationDelta * 8.0f);
	Root->SetRenderScale(FVector2D(1.0f + 0.12f * PulseAlpha));
}

// --- 게이지 표시와 입력 반응 -----------------------------

void UTerGrabMashWidget::SetGauge(float InGauge, float TimeLeft)
{
	const float Percent = FMath::Clamp(InGauge, 0.0f, 1.0f);
	if (GaugeBar && GaugeBar->GetPercent() != Percent)
	{
		GaugeBar->SetPercent(Percent);
	}
}

void UTerGrabMashWidget::Pulse()
{
	if (WA_Clicked)
	{
		PlayAnimation(WA_Clicked, 0.0f, 1, EUMGSequencePlayMode::Forward, 1.0f, true);
		return;
	}

	PulseAlpha = 1.0f;
}

// --- 잡기 세션 메시지 -----------------------------

void UTerGrabMashWidget::HandleGaugeMessage(FGameplayTag Channel, const FTerGrabMashGaugeMessage& Message)
{
	const APlayerController* OwningPlayer = GetOwningPlayer();
	if (!OwningPlayer || Message.PlayerController != OwningPlayer || !Message.SessionId.IsValid())
	{
		return;
	}

	if (!Message.bVisible)
	{
		if (Message.SessionId == ActiveSessionId)
		{
			BeginFadeOut();
		}
		return;
	}

	if (Message.SessionId != ActiveSessionId)
	{
		if (ActiveSessionId.IsValid() && !Message.bStarted)
		{
			return;
		}

		ResetGauge();
		ActiveSessionId = Message.SessionId;
		ActiveAnchorFadeInCurve = AnchorFadeInCurve.Get();
		ActiveLineDrawCurve = LineDrawCurve.Get();
		ActiveFadeOutCurve = FadeOutCurve.Get();
		if (const ACharacter* Boss = Message.Boss.Get())
		{
			BossPresentation.Mesh = Boss->GetMesh();
		}
		if (const ACharacter* Captive = Message.Captive.Get())
		{
			PlayerPresentation.Mesh = Captive->GetMesh();
		}
		UpdateAppearance(0.0f);
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (bFadingOut)
	{
		return;
	}

	GrabMashViewModel->SetProgress(Message.Gauge, Message.GunFireRemainingPercent, Message.GunFiringProgressPercent);
	ApplyGaugeMaterials();
	SetGauge(Message.Gauge, Message.TimeLeft);
	if (Message.bPulse)
	{
		Pulse();
	}
}

void UTerGrabMashWidget::ResetGauge()
{
	if (WA_Clicked && IsAnimationPlaying(WA_Clicked))
	{
		StopAnimation(WA_Clicked);
	}
	ActiveSessionId.Invalidate();
	ActiveAnchorFadeInCurve.Reset();
	ActiveLineDrawCurve.Reset();
	ActiveFadeOutCurve.Reset();
	PulseAlpha = 0.0f;
	AppearElapsed = 0.0f;
	FadeOutElapsed = 0.0f;
	bFadingOut = false;
	BossPresentation.SetReveal(FVector::ZeroVector);
	PlayerPresentation.SetReveal(FVector::ZeroVector);
	BossPresentation.ResetLabel();
	PlayerPresentation.ResetLabel();
	BossPresentation.ResetAnchor(GrabBossGaugeAnchor);
	PlayerPresentation.ResetAnchor(GrabPlayerGaugeAnchor);
	BossPresentation.SetPercent(0.0f);
	BossPresentation.SetSecondaryPercent(0.0f);
	PlayerPresentation.SetPercent(0.0f);
	UTerUIEffectLibrary::ApplyOpacity(this, 1.0f);
	if (Root)
	{
		Root->SetRenderScale(FVector2D(1.0f));
	}
	if (GrabMashViewModel)
	{
		GrabMashViewModel->SetProgress(0.0f, 0.0f, 0.0f);
	}
	SetGauge(0.0f, 0.0f);
	SetVisibility(ESlateVisibility::Collapsed);
}

// --- 등장·퇴장 연출 -----------------------------

void UTerGrabMashWidget::RequestAppearanceCurves()
{
	TArray<FSoftObjectPath> Paths;
	for (const TSoftObjectPtr<UCurveFloat>* Curve : {&AnchorFadeInCurve, &LineDrawCurve, &FadeOutCurve})
	{
		if (!Curve->IsNull())
		{
			Paths.AddUnique(Curve->ToSoftObjectPath());
		}
	}
	if (!Paths.IsEmpty())
	{
		AppearanceCurveLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
	}
}

void UTerGrabMashWidget::BeginFadeOut()
{
	if (bFadingOut)
	{
		return;
	}
	if (FadeOutDuration <= 0.0f)
	{
		ResetGauge();
		return;
	}
	bFadingOut = true;
	FadeOutElapsed = 0.0f;
}

void UTerGrabMashWidget::UpdateAppearance(float DeltaSeconds)
{
	using namespace TerGrabMashAnimation;
	if (bFadingOut)
	{
		FadeOutElapsed += DeltaSeconds;
		const float Progress = NormalizedTime(FadeOutElapsed, FadeOutDuration);
		if (Progress >= 1.0f)
		{
			ResetGauge();
			return;
		}
		UTerUIEffectLibrary::ApplyOpacity(this, EvaluateCurve(ActiveFadeOutCurve.Get(), Progress, 1.0f - Progress));
		return;
	}

	const float GaugeDuration = FMath::Max(AppearBlinkDuration,
		AnchorFadeInDuration + LineDrawDuration + FMath::Max(CellRevealDuration, TextDecodeDuration));
	const float EndTime = FMath::Max3(BossAppearDelay + GaugeDuration, PlayerAppearDelay + GaugeDuration,
		KeyHintAppearDelay + AppearBlinkDuration);
	if (AppearElapsed > EndTime)
	{
		return;
	}
	AppearElapsed += DeltaSeconds;
	UpdateGaugeAppearance(BossPresentation, GrabBossGaugeAnchor ? static_cast<UWidget*>(GrabBossGaugeAnchor.Get()) : GrabBossGauge.Get(),
		AppearElapsed - BossAppearDelay);
	UpdateGaugeAppearance(PlayerPresentation, GrabPlayerGaugeAnchor ? static_cast<UWidget*>(GrabPlayerGaugeAnchor.Get()) : GrabPlayerGauge.Get(),
		AppearElapsed - PlayerAppearDelay);
	UTerUIEffectLibrary::ApplyOpacity(WBP_KeyHint, GetAppearBlinkOpacity(AppearElapsed - KeyHintAppearDelay));
}

void UTerGrabMashWidget::UpdateGaugeAppearance(FGaugePresentation& Presentation, UWidget* GaugeWidget, float Age)
{
	using namespace TerGrabMashAnimation;
	const float AnchorTime = NormalizedTime(Age, AnchorFadeInDuration);
	const float LineTime = NormalizedTime(Age - AnchorFadeInDuration, LineDrawDuration);
	const float CellsAge = Age - AnchorFadeInDuration - LineDrawDuration;
	const float LineEaseOut = 1.0f - FMath::Square(1.0f - LineTime);
	const float Anchor = AnchorTime <= 0.0f ? 0.0f : EvaluateCurve(ActiveAnchorFadeInCurve.Get(), AnchorTime, AnchorTime);
	const float Line = LineTime <= 0.0f ? 0.0f : EvaluateCurve(ActiveLineDrawCurve.Get(), LineTime, LineEaseOut);
	Presentation.SetReveal(FVector(Anchor, Line, NormalizedTime(CellsAge, CellRevealDuration)));
	UTerUIEffectLibrary::ApplyOpacity(GaugeWidget, GetAppearBlinkOpacity(Age));
	Presentation.UpdateLabel(CellsAge < 0.0f ? -1.0f : NormalizedTime(CellsAge, TextDecodeDuration));
}

float UTerGrabMashWidget::GetAppearBlinkOpacity(float Age) const
{
	if (Age < 0.0f)
	{
		return 0.0f;
	}
	if (AppearBlinkDuration <= 0.0f || Age >= AppearBlinkDuration)
	{
		return 1.0f;
	}
	return UTerUIEffectLibrary::GetToggleBlink(Age / AppearBlinkDuration, AppearBlinkCount, true);
}

// --- 머티리얼 진행도 -----------------------------

void UTerGrabMashWidget::ApplyGaugeMaterials()
{
	BossPresentation.SetPercent(1.0f - GrabMashViewModel->GunFireRemainingPercent);
	BossPresentation.SetSecondaryPercent(GrabMashViewModel->GunFiringProgressPercent);
	PlayerPresentation.SetPercent(GrabMashViewModel->GrabGaugePercent);
}

void UTerGrabMashWidget::FGaugePresentation::Initialize(UImage* Image, USizeBox* Anchor)
{
	Material = Image ? Image->GetDynamicMaterial() : nullptr;
	LastPercent = -1.0f;
	LastSecondaryPercent = -1.0f;
	LastReveal = FVector(-1.0);
	Label.Reset();
	if (const UPanelWidget* Overlay = Image ? Image->GetParent() : nullptr)
	{
		for (int32 Index = 0; Index < Overlay->GetChildrenCount(); ++Index)
		{
			if (UTextBlock* Text = Cast<UTextBlock>(Overlay->GetChildAt(Index)))
			{
				Label = Text;
				break;
			}
		}
	}
	if (Anchor)
	{
		DesignerTranslation = Anchor->GetRenderTransform().Translation;
		DesignerVisibility = Anchor->GetVisibility();
	}
}

void UTerGrabMashWidget::FGaugePresentation::SetPercent(float Percent)
{
	if (UMaterialInstanceDynamic* Instance = Material.Get(); Instance && LastPercent != Percent)
	{
		static const FName PercentParameter(TEXT("Percent"));
		Instance->SetScalarParameterValue(PercentParameter, Percent);
		LastPercent = Percent;
	}
}

void UTerGrabMashWidget::FGaugePresentation::SetSecondaryPercent(float Percent)
{
	if (UMaterialInstanceDynamic* Instance = Material.Get(); Instance && LastSecondaryPercent != Percent)
	{
		static const FName SecondaryPercentParameter(TEXT("SecondaryPercent"));
		Instance->SetScalarParameterValue(SecondaryPercentParameter, Percent);
		LastSecondaryPercent = Percent;
	}
}

void UTerGrabMashWidget::FGaugePresentation::SetReveal(const FVector& Reveal)
{
	UMaterialInstanceDynamic* Instance = Material.Get();
	if (!Instance)
	{
		return;
	}
	static const FName AnchorParameter(TEXT("AnchorReveal"));
	static const FName LineParameter(TEXT("LineReveal"));
	static const FName CellsParameter(TEXT("CellsReveal"));
	if (LastReveal.X != Reveal.X)
	{
		Instance->SetScalarParameterValue(AnchorParameter, Reveal.X);
	}
	if (LastReveal.Y != Reveal.Y)
	{
		Instance->SetScalarParameterValue(LineParameter, Reveal.Y);
	}
	if (LastReveal.Z != Reveal.Z)
	{
		Instance->SetScalarParameterValue(CellsParameter, Reveal.Z);
	}
	LastReveal = Reveal;
}

// --- 게이지 텍스트 복호화 -----------------------------

void UTerGrabMashWidget::FGaugePresentation::PrepareLabel(const FString& Characters)
{
	if (UTextBlock* Text = Label.Get())
	{
		OriginalLabel = Text->GetText();
		LabelDecode = UTerUIEffectLibrary::PrepareTextDecode(OriginalLabel.ToString(), Characters);
	}
}

void UTerGrabMashWidget::FGaugePresentation::UpdateLabel(float Progress)
{
	UTextBlock* Text = Label.Get();
	if (!Text || bLabelDecoded || Progress < 0.0f)
	{
		return;
	}
	UTerUIEffectLibrary::ApplyOpacity(Text, 1.0f);
	if (Progress >= 1.0f)
	{
		Text->SetText(OriginalLabel);
		bLabelDecoded = true;
		return;
	}
	Text->SetText(FText::FromString(UTerUIEffectLibrary::EvaluateTextDecode(LabelDecode, Progress)));
}

void UTerGrabMashWidget::FGaugePresentation::ResetLabel()
{
	bLabelDecoded = false;
	if (UTextBlock* Text = Label.Get())
	{
		Text->SetText(OriginalLabel);
		UTerUIEffectLibrary::ApplyOpacity(Text, 0.0f);
	}
}

// --- 본·소켓 앵커 투영 -----------------------------

void UTerGrabMashWidget::FGaugePresentation::UpdateAnchor(
	USizeBox* Anchor, APlayerController& Player, const FGeometry& ScreenGeometry, FName BoneOrSocket) const
{
	const USkeletalMeshComponent* TargetMesh = Mesh.Get();
	if (!Anchor || BoneOrSocket.IsNone() || !TargetMesh || !TargetMesh->DoesSocketExist(BoneOrSocket))
	{
		return;
	}

	const UPanelWidget* Parent = Anchor->GetParent();
	if (!Parent)
	{
		return;
	}
	const FGeometry& ParentGeometry = Parent->GetCachedGeometry();
	const FVector2D ParentSize = ParentGeometry.GetLocalSize();
	if (ParentSize.X <= 0.0 || ParentSize.Y <= 0.0)
	{
		return;
	}

	FVector2D ScreenPosition;
	const bool bProjected = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(
		&Player, TargetMesh->GetSocketLocation(BoneOrSocket), ScreenPosition, true);
	const ESlateVisibility ProjectedVisibility = bProjected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
	if (Anchor->GetVisibility() != ProjectedVisibility)
	{
		Anchor->SetVisibility(ProjectedVisibility);
	}
	if (!bProjected)
	{
		return;
	}

	const FVector2D TargetLocal = ParentGeometry.AbsoluteToLocal(ScreenGeometry.LocalToAbsolute(ScreenPosition));
	// Size Box의 좌상단 (0, 0)을 사용하고, 이전 프레임의 RenderTranslation은 제외한다.
	const FGeometry& AnchorGeometry = Anchor->GetCachedGeometry();
	const FVector2D AnchorAbsolute = TransformPoint(AnchorGeometry.GetAccumulatedLayoutTransform(), FVector2D::ZeroVector);
	const FVector2D AnchorLocal = ParentGeometry.AbsoluteToLocal(AnchorAbsolute);
	const FVector2D Translation = TargetLocal - AnchorLocal;
	if (!Anchor->GetRenderTransform().Translation.Equals(Translation, 0.1))
	{
		Anchor->SetRenderTranslation(Translation);
	}
}

void UTerGrabMashWidget::FGaugePresentation::ResetAnchor(USizeBox* Anchor)
{
	Mesh.Reset();
	if (Anchor)
	{
		Anchor->SetRenderTranslation(DesignerTranslation);
		Anchor->SetVisibility(DesignerVisibility);
	}
}
