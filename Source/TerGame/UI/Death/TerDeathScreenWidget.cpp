#include "UI/Death/TerDeathScreenWidget.h"

#include "GameModes/TerGameMode.h"
#include "Player/TerPlayerController.h"
#include "Player/TerRespawnTags.h"
#include "Player/TerRespawnTypes.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "Camera/TerCameraTags.h"
#include "GameFramework/Pawn.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "Blueprint/WidgetTree.h"
#include "CommonTextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/Image.h"
#include "Materials/MaterialInstanceDynamic.h"

UTerDeathScreenWidget::UTerDeathScreenWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	InputConfig = ETerUIWidgetInputMode::Default;
	WorldNoiseEntry = TerCameraTags::ScreenEffect_Player_Death_ScreenShown;
}

void UTerDeathScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();
	DeactivateWidget();
	SetVisibility(ESlateVisibility::Collapsed);
	if (ATerPlayerController* Controller = Cast<ATerPlayerController>(GetOwningPlayer()))
	{
		Controller->RegisterDeathScreen(this);
	}
}

void UTerDeathScreenWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	if (ErrorTitle && ErrorTitleTextStyle)
	{
		const FSlateColor TitleColor = ErrorTitle->GetColorAndOpacity();
		ErrorTitle->SetStyle(ErrorTitleTextStyle);
		ErrorTitle->SetColorAndOpacity(TitleColor);
	}
	if (DeathDim)
	{
		FLinearColor Color = DimColor;
		Color.A = FMath::Clamp(DimOpacity, 0.0f, 1.0f);
		DeathDim->SetColorAndOpacity(Color);
	}
	BuildErrorLogs();
	if (!IsDesignTime() && IsActivated() && bIntroStarted && !bIntroFinished && !bExiting) StartErrorLogs();
}

void UTerDeathScreenWidget::BuildErrorLogs()
{
	LeftRows.Reset();
	RightRows.Reset();
	if (!WidgetTree) return;
	const auto Populate = [this](UVerticalBox* Box, const TArray<FText>& Lines,
		TArray<TObjectPtr<UCommonTextBlock>>& Rows, bool bBottomUp)
	{
		if (!Box) return;
		Box->ClearChildren();
		Rows.SetNum(Lines.Num());
		for (int32 SlotIndex = 0; SlotIndex < Lines.Num(); ++SlotIndex)
		{
			const int32 Index = bBottomUp ? Lines.Num() - SlotIndex - 1 : SlotIndex;
			UCommonTextBlock* Row = WidgetTree->ConstructWidget<UCommonTextBlock>();
			Row->SetText(Lines[Index]);
			if (LogTextStyle) Row->SetStyle(LogTextStyle);
			Row->SetColorAndOpacity(ErrorLogColor);
			Row->SetJustification(ETextJustify::Left);
			Row->SetVisibility(ESlateVisibility::HitTestInvisible);
			Row->SetRenderOpacity(IsDesignTime() || bIntroFinished ? 1.0f : 0.0f);
			UVerticalBoxSlot* Slot = Box->AddChildToVerticalBox(Row);
			Slot->SetPadding(FMargin(0.0f, 2.0f));
			Rows[Index] = Row;
		}
	};
	Populate(LeftErrorLog, LeftErrorLines, LeftRows, false);
	Populate(RightErrorLog, RightErrorLines, RightRows, true);
}

void UTerDeathScreenWidget::StartErrorLogs()
{
	StopErrorLogs(false);
	for (UCommonTextBlock* Row : LeftRows) if (Row) Row->SetRenderOpacity(0.0f);
	for (UCommonTextBlock* Row : RightRows) if (Row) Row->SetRenderOpacity(0.0f);
	NextLogRow = 0;
	const int32 Count = FMath::Max(LeftRows.Num(), RightRows.Num());
	if (Count == 0) return;
	RevealNextErrorRows(0.0f);
	if (NextLogRow < Count)
	{
		const float Duration = FMath::IsFinite(IntroDuration) ? FMath::Clamp(IntroDuration, 0.1f, 5.0f) : 2.0f;
		ErrorLogTicker = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &ThisClass::RevealNextErrorRows), Duration / Count);
	}
}

bool UTerDeathScreenWidget::RevealNextErrorRows(float)
{
	for (const auto* Rows : {&LeftRows, &RightRows})
	{
		if (Rows->IsValidIndex(NextLogRow))
		{
			if (UCommonTextBlock* Row = (*Rows)[NextLogRow])
			{
				Row->SetRenderOpacity(1.0f);
				UTerUIEffectLibrary::RevealWidgetText(this, Row, TextReveal);
			}
		}
	}
	++NextLogRow;
	const bool bContinue = NextLogRow < FMath::Max(LeftRows.Num(), RightRows.Num());
	if (!bContinue) ErrorLogTicker.Reset();
	return bContinue;
}

void UTerDeathScreenWidget::StopErrorLogs(bool bShowAll)
{
	FTSTicker::GetCoreTicker().RemoveTicker(ErrorLogTicker);
	ErrorLogTicker.Reset();
	if (bShowAll)
	{
		// 인트로 종료 시 아직 시작하지 않은 줄만 복호화한다. 진행 중인 연출은 자르지 않는다.
		while (NextLogRow < FMath::Max(LeftRows.Num(), RightRows.Num())) RevealNextErrorRows(0.0f);
	}
}

void UTerDeathScreenWidget::NativeOnActivated()
{
	Super::NativeOnActivated();
	InputReadyListener.Unregister();
	FTSTicker::GetCoreTicker().RemoveTicker(IntroDelayTicker);
	IntroDelayTicker.Reset();
	bInputReady = false;
	bIntroFinished = false;
	bIntroStarted = false;
	bBackgroundComplete = false;
	bHintVisible = false;
	bHintDelayElapsed = false;
	bExiting = false;
	if (LeftRows.Num() != LeftErrorLines.Num() || RightRows.Num() != RightErrorLines.Num()) BuildErrorLogs();
	if (UTerUITextRevealExtension* Reveal = GetExtension<UTerUITextRevealExtension>()) Reveal->StopAll();
	StopAllAnimations();
	StopErrorLogs(false);
	HideIntroText();
	if (RespawnKeyHint)
	{
		RespawnKeyHint->SetHint(ETerUIKeyHint::Respawn);
		RespawnKeyHint->SetVisibility(ESlateVisibility::Hidden);
	}
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		InputReadyListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerRespawnTags::Message_Respawn_InputReady, this, &ThisClass::HandleInputReady);
	}
	const ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr;
	bInputReady = Mode && Mode->IsRespawnInputReadyFor(Cast<ATerPlayerController>(GetOwningPlayer()));
	RequestWorldNoise(false);
	StartDeathEffects();
	StartHintDelay();
}

void UTerDeathScreenWidget::HideIntroText()
{
	if (ErrorTitle) ErrorTitle->SetRenderOpacity(0.0f);
	for (const FName Name : {FName(TEXT("ErrorLine1")), FName(TEXT("ErrorLine2")), FName(TEXT("ErrorLine3"))})
	{
		if (UWidget* Text = GetWidgetFromName(Name)) Text->SetRenderOpacity(0.0f);
	}
	for (UCommonTextBlock* Row : LeftRows) if (Row) Row->SetRenderOpacity(0.0f);
	for (UCommonTextBlock* Row : RightRows) if (Row) Row->SetRenderOpacity(0.0f);
}

void UTerDeathScreenWidget::RevealIntroText()
{
	if (ErrorTitle)
	{
		ErrorTitle->SetRenderOpacity(1.0f);
		UTerUIEffectLibrary::RevealWidgetText(this, ErrorTitle, TextReveal, TitleRevealDelay);
	}
	int32 Index = 0;
	for (const FName Name : {FName(TEXT("ErrorLine1")), FName(TEXT("ErrorLine2")), FName(TEXT("ErrorLine3"))})
	{
		if (UTextBlock* Text = Cast<UTextBlock>(GetWidgetFromName(Name)))
		{
			Text->SetRenderOpacity(1.0f);
			UTerUIEffectLibrary::RevealWidgetText(this, Text, TextReveal,
				ErrorTextStartDelay + Index * ErrorTextInterval);
		}
		++Index;
	}
}

void UTerDeathScreenWidget::ScheduleDeathIntro()
{
	const float Delay = FMath::IsFinite(IntroStartDelay) ? FMath::Max(0.0f, IntroStartDelay) : 0.0f;
	if (Delay == 0.0f)
	{
		HandleIntroDelayElapsed(0.0f);
		return;
	}
	IntroDelayTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::HandleIntroDelayElapsed), Delay);
}

bool UTerDeathScreenWidget::HandleIntroDelayElapsed(float)
{
	IntroDelayTicker.Reset();
	if (bExiting || !IsActivated() || bIntroStarted) return false;
	bIntroStarted = true;
	StartErrorLogs();
	ReceiveDeathStarted();
	RevealIntroText();
	return false;
}

void UTerDeathScreenWidget::StartHintDelay()
{
	FTSTicker::GetCoreTicker().RemoveTicker(HintDelayTicker);
	HintDelayTicker.Reset();
	if (bExiting || !IsActivated()) return;
	const float Delay = FMath::IsFinite(HintDelay) ? FMath::Max(0.0f, HintDelay) : 2.0f;
	if (Delay == 0.0f)
	{
		HandleHintDelayElapsed(0.0f);
		return;
	}
	HintDelayTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::HandleHintDelayElapsed), Delay);
}

bool UTerDeathScreenWidget::HandleHintDelayElapsed(float)
{
	HintDelayTicker.Reset();
	if (!bExiting && IsActivated())
	{
		bHintDelayElapsed = true;
		RefreshHint();
	}
	return false;
}

void UTerDeathScreenWidget::StartDeathEffects()
{
	StopDeathEffects();
	if (DeathDim) DeathDim->SetRenderOpacity(0.0f);
	if (DeathBackground)
	{
		DeathBackground->SetRenderOpacity(1.0f);
		DeathGlitchMID = DeathBackground->GetDynamicMaterial();
		if (DeathGlitchMID) DeathGlitchMID->SetScalarParameterValue(TEXT("Progress"), 0.0f);
	}
	DeathEffectStartedAt = FPlatformTime::Seconds();
	DeathEffectTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::TickDeathEffects));
}

bool UTerDeathScreenWidget::TickDeathEffects(float)
{
	if (bExiting || !IsActivated() || !GetWorld() || GetWorld()->bIsTearingDown)
	{
		DeathEffectTicker.Reset();
		return false;
	}
	const float Speed = FMath::IsFinite(EffectSpeed) ? FMath::Clamp(EffectSpeed, 0.25f, 4.0f) : 1.0f;
	const float Elapsed = static_cast<float>(FPlatformTime::Seconds() - DeathEffectStartedAt) * Speed;
	const float DimTime = FMath::IsFinite(DimDuration) ? FMath::Clamp(DimDuration, 0.1f, 5.0f) : 0.5f;
	const float GlitchTime = FMath::IsFinite(DeathGlitchDuration) ? FMath::Clamp(DeathGlitchDuration, 0.1f, 5.0f) : 0.5f;
	if (DeathDim) DeathDim->SetRenderOpacity(FMath::SmoothStep(0.0f, DimTime, Elapsed));
	if (DeathGlitchMID) DeathGlitchMID->SetScalarParameterValue(TEXT("Progress"), FMath::Clamp(Elapsed / GlitchTime, 0.0f, 1.0f));
	if (!bBackgroundComplete && Elapsed >= DimTime)
	{
		bBackgroundComplete = true;
		ScheduleDeathIntro();
		if (bExiting || !IsActivated()) return false;
	}
	if (Elapsed < FMath::Max(DimTime, GlitchTime)) return true;
	if (DeathBackground) DeathBackground->SetRenderOpacity(0.0f);
	DeathEffectTicker.Reset();
	return false;
}

void UTerDeathScreenWidget::StopDeathEffects()
{
	FTSTicker::GetCoreTicker().RemoveTicker(DeathEffectTicker);
	DeathEffectTicker.Reset();
	DeathGlitchMID = nullptr;
}

void UTerDeathScreenWidget::HandleInputReady(FGameplayTag, const FTerRespawnInputReadyMessage& Message)
{
	if (Message.PlayerController != GetOwningPlayer()) return;
	bInputReady = Message.bReady;
	RefreshHint();
}

void UTerDeathScreenWidget::NotifyDeathIntroFinished()
{
	if (!IsActivated() || bExiting || !bIntroStarted) return;
	bIntroFinished = true;
	StopErrorLogs(true);
	RefreshHint();
}

void UTerDeathScreenWidget::RefreshHint()
{
	const bool bVisible = bInputReady && bHintDelayElapsed && !bExiting;
	if (bHintVisible == bVisible) return;
	bHintVisible = bVisible;
	if (RespawnKeyHint) RespawnKeyHint->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	ReceiveRespawnHintChanged(bVisible);
	if (bVisible && RespawnKeyHint)
	{
		if (UTextBlock* Label = Cast<UTextBlock>(RespawnKeyHint->GetWidgetFromName(TEXT("KeyLabel"))))
		{
			Label->SetRenderOpacity(1.0f);
			UTerUIEffectLibrary::RevealWidgetText(this, Label, TextReveal);
		}
	}
}

void UTerDeathScreenWidget::BeginExit()
{
	if (bExiting) return;
	bExiting = true;
	RequestWorldNoise(true);
	if (UTerUITextRevealExtension* Reveal = GetExtension<UTerUITextRevealExtension>()) Reveal->StopAll();
	FTSTicker::GetCoreTicker().RemoveTicker(IntroDelayTicker);
	IntroDelayTicker.Reset();
	FTSTicker::GetCoreTicker().RemoveTicker(HintDelayTicker);
	HintDelayTicker.Reset();
	StopDeathEffects();
	StopErrorLogs(false);
	InputReadyListener.Unregister();
	RefreshHint();
	ReceiveDeathExit();
}

void UTerDeathScreenWidget::NativeOnDeactivated()
{
	BeginExit();
	Super::NativeOnDeactivated();
}

void UTerDeathScreenWidget::NativeDestruct()
{
	BeginExit();
	if (ATerPlayerController* Controller = Cast<ATerPlayerController>(GetOwningPlayer()))
	{
		Controller->UnregisterDeathScreen(this);
	}
	Super::NativeDestruct();
}

void UTerDeathScreenWidget::RequestWorldNoise(bool bStop)
{
	UTerScreenEffectFunctions::StopScreenEffect(WorldNoiseHandle);
	WorldNoiseHandle = FTerScreenEffectHandle();
	if (bStop)
	{
		return;
	}
	FTerScreenEffectRequest Request;
	Request.Target = GetOwningPlayerPawn();
	Request.Instigator = Request.Target;
	Request.EntryTag = WorldNoiseEntry;
	WorldNoiseHandle = UTerScreenEffectFunctions::PlayScreenEffect(Request);
}
