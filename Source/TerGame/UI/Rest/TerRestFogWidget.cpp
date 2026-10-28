#include "UI/Rest/TerRestFogWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Image.h"
#include "Player/Abilities/TerGameplayAbility_Rest.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerState.h"
#include "GameFramework/PlayerController.h"

UTerRestFogWidget::UTerRestFogWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	bUseWorldTime = true;
}

void UTerRestFogWidget::NativeConstruct()
{
	Super::NativeConstruct();
	PresentationListener.Unregister();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	ClearVisuals();
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		PresentationListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::Message_Rest_Presentation, this, &ThisClass::HandlePresentation);
	}
}

void UTerRestFogWidget::StopVisuals()
{
	Playback = EPlayback::None;
	FWidgetAnimationDynamicEvent Finished;
	Finished.BindDynamic(this, &ThisClass::HandleCoverFinished);
	if (FogCover) UnbindFromAnimationFinished(FogCover, Finished);
	Finished.BindDynamic(this, &ThisClass::HandleRevealFinished);
	if (FogReveal) UnbindFromAnimationFinished(FogReveal, Finished);
	StopAllAnimations();
	FlushAnimations();
}

void UTerRestFogWidget::ClearVisuals()
{
	ActiveSession.Reset();
	StopVisuals();
	if (FogImage)
	{
		FogImage->SetRenderOpacity(0.0f);
		FogImage->SetVisibility(ESlateVisibility::Collapsed);
	}
	ReceiveClear();
}

void UTerRestFogWidget::HandlePresentation(FGameplayTag, const FTerRestPresentationMessage& Message)
{
	const APlayerController* PC = GetOwningPlayer();
	if (!PC || Message.PlayerState != PC->PlayerState || !Message.Session) return;
	if (Message.Event == ETerRestPresentationEvent::CoverStarted || Message.Event == ETerRestPresentationEvent::Covered)
	{
		if (Message.bExternalPresentation)
		{
			ClearVisuals();
			return;
		}
		StopVisuals();
		ActiveSession = Message.Session;
		if (FogImage) FogImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (Message.Event == ETerRestPresentationEvent::Covered)
		{
			Playback = EPlayback::Covered;
			if (FogImage) FogImage->SetRenderOpacity(1.0f);
			ReceiveSetCovered();
			return;
		}
		Playback = EPlayback::Cover;
		if (FogImage) FogImage->SetRenderOpacity(0.0f);
		ReceiveCover();
		if (FogCover && ActiveSession == Message.Session && Playback == EPlayback::Cover)
		{
			FWidgetAnimationDynamicEvent Finished;
			Finished.BindDynamic(this, &ThisClass::HandleCoverFinished);
			BindToAnimationFinished(FogCover, Finished);
			PlayAnimation(FogCover, 0.0f, 1, EUMGSequencePlayMode::Forward,
				FogCover->GetEndTime() / FMath::Clamp(CoverDuration, 0.1f, 5.0f));
		}
	}
	else if (ActiveSession == Message.Session)
	{
		if (Message.Event == ETerRestPresentationEvent::RevealStarted)
		{
			StopVisuals();
			Playback = EPlayback::Reveal;
			ReceiveReveal();
			if (FogReveal && ActiveSession == Message.Session && Playback == EPlayback::Reveal)
			{
				FWidgetAnimationDynamicEvent Finished;
				Finished.BindDynamic(this, &ThisClass::HandleRevealFinished);
				BindToAnimationFinished(FogReveal, Finished);
				PlayAnimation(FogReveal, 0.0f, 1, EUMGSequencePlayMode::Forward,
					FogReveal->GetEndTime() / FMath::Clamp(RevealDuration, 0.1f, 5.0f));
			}
		}
		else if (Message.Event == ETerRestPresentationEvent::Revealed || Message.Event == ETerRestPresentationEvent::Aborted
			|| Message.Event == ETerRestPresentationEvent::RestEnded)
		{
			ClearVisuals();
		}
	}
}

void UTerRestFogWidget::HandleCoverFinished()
{
	UTerGameplayAbility_Rest* Session = ActiveSession.Get();
	if (Playback != EPlayback::Cover || !Session) return;
	Playback = EPlayback::Covered;
	Session->NotifyFogCovered();
}

void UTerRestFogWidget::HandleRevealFinished()
{
	UTerGameplayAbility_Rest* Session = ActiveSession.Get();
	if (Playback != EPlayback::Reveal || !Session) return;
	Playback = EPlayback::None;
	Session->NotifyFogRevealed();
}

void UTerRestFogWidget::NativeDestruct()
{
	PresentationListener.Unregister();
	ClearVisuals();
	Super::NativeDestruct();
}
