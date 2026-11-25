#include "UI/Grab/TerGrabMashWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "MVVMSubsystem.h"
#include "View/MVVMView.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/Grab/TerGrabMashViewModel.h"
#include "QTE/TerQTETags.h"
#include "QTE/TerQTETypes.h"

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
	Super::NativeDestruct();
}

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
			ResetGauge();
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
		if (const ACharacter* Boss = Message.Boss.Get())
		{
			BossPresentation.Mesh = Boss->GetMesh();
		}
		if (const ACharacter* Captive = Message.Captive.Get())
		{
			PlayerPresentation.Mesh = Captive->GetMesh();
		}
		UTerUIEffectLibrary::ApplyOpacity(this, AppearBlinkDuration > 0.0f ? 0.0f : 1.0f);
		SetVisibility(ESlateVisibility::HitTestInvisible);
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
	ActiveSessionId.Invalidate();
	PulseAlpha = 0.0f;
	AppearBlinkElapsed = 0.0f;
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
	PulseAlpha = 1.0f;
}

void UTerGrabMashWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!ActiveSessionId.IsValid())
	{
		return;
	}

	if (AppearBlinkElapsed < AppearBlinkDuration)
	{
		AppearBlinkElapsed = FMath::Min(AppearBlinkElapsed + InDeltaTime, AppearBlinkDuration);
		const float Opacity = AppearBlinkElapsed < AppearBlinkDuration
			? UTerUIEffectLibrary::GetToggleBlink(AppearBlinkElapsed / AppearBlinkDuration, AppearBlinkCount, false)
			: 1.0f;
		UTerUIEffectLibrary::ApplyOpacity(this, Opacity);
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

	if (PulseAlpha <= 0.0f || !Root) { return; }
	PulseAlpha = FMath::Max(0.0f, PulseAlpha - InDeltaTime * 8.0f);
	Root->SetRenderScale(FVector2D(1.0f + 0.12f * PulseAlpha));
}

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
