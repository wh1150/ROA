#include "UI/Rest/TerRestFogWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Image.h"
#include "Player/Abilities/TerGameplayAbility_Rest.h"
#include "Player/Abilities/TerGameplayAbility_Portal.h"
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
	PortalPresentationListener.Unregister();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	ClearVisuals();
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		PresentationListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::Message_Rest_Presentation, this, &ThisClass::HandlePresentation);
		PortalPresentationListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::Message_Portal_Presentation, this, &ThisClass::HandlePortalPresentation);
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
	if (!PC || Message.PlayerState != PC->PlayerState || !Message.Session)
	{
		return;
	}
	if (Message.bExternalPresentation
		&& (Message.Event == ETerRestPresentationEvent::CoverStarted || Message.Event == ETerRestPresentationEvent::Covered))
	{
		ClearVisuals();
		return;
	}
	HandleFogPresentation(Message.Session, Message.Event);
}

void UTerRestFogWidget::HandlePortalPresentation(FGameplayTag, const FTerPortalPresentationMessage& Message)
{
	const APlayerController* PC = GetOwningPlayer();
	if (!PC || Message.PlayerState != PC->PlayerState || !Message.Session)
	{
		return;
	}
	ETerRestPresentationEvent Event = ETerRestPresentationEvent::Aborted;
	switch (Message.Event)
	{
	case ETerPortalPresentationEvent::CoverStarted:
		Event = ETerRestPresentationEvent::CoverStarted;
		break;
	case ETerPortalPresentationEvent::Covered:
		Event = ETerRestPresentationEvent::Covered;
		break;
	case ETerPortalPresentationEvent::RevealStarted:
		Event = ETerRestPresentationEvent::RevealStarted;
		break;
	case ETerPortalPresentationEvent::Revealed:
		Event = ETerRestPresentationEvent::Revealed;
		break;
	case ETerPortalPresentationEvent::Aborted:
		break;
	}
	HandleFogPresentation(Message.Session, Event, Message.Duration);
}

void UTerRestFogWidget::HandleFogPresentation(UObject* Session, ETerRestPresentationEvent Event, float Duration)
{
	if (Event == ETerRestPresentationEvent::CoverStarted || Event == ETerRestPresentationEvent::Covered)
	{
		StopVisuals();
		ActiveSession = Session;
		if (FogImage)
		{
			FogImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		if (Event == ETerRestPresentationEvent::Covered)
		{
			Playback = EPlayback::Covered;
			if (FogImage)
			{
				FogImage->SetRenderOpacity(1.0f);
			}
			ReceiveSetCovered();
			return;
		}
		Playback = EPlayback::Cover;
		if (FogImage)
		{
			FogImage->SetRenderOpacity(0.0f);
		}
		ReceiveCover();
		if (FogCover && ActiveSession == Session && Playback == EPlayback::Cover)
		{
			float PlaybackDuration = FMath::Clamp(CoverDuration, 0.1f, 5.0f);
			if (Duration > 0.0f)
			{
				PlaybackDuration = FMath::Max(Duration, 0.1f);
			}
			FWidgetAnimationDynamicEvent Finished;
			Finished.BindDynamic(this, &ThisClass::HandleCoverFinished);
			BindToAnimationFinished(FogCover, Finished);
			PlayAnimation(FogCover, 0.0f, 1, EUMGSequencePlayMode::Forward,
				(FogCover->GetEndTime() - FogCover->GetStartTime()) / PlaybackDuration);
		}
	}
	else if (ActiveSession == Session)
	{
		if (Event == ETerRestPresentationEvent::RevealStarted)
		{
			StopVisuals();
			Playback = EPlayback::Reveal;
			ReceiveReveal();
			if (FogReveal && ActiveSession == Session && Playback == EPlayback::Reveal)
			{
				float PlaybackDuration = FMath::Clamp(RevealDuration, 0.1f, 5.0f);
				if (Duration > 0.0f)
				{
					PlaybackDuration = FMath::Max(Duration, 0.1f);
				}
				FWidgetAnimationDynamicEvent Finished;
				Finished.BindDynamic(this, &ThisClass::HandleRevealFinished);
				BindToAnimationFinished(FogReveal, Finished);
				PlayAnimation(FogReveal, 0.0f, 1, EUMGSequencePlayMode::Forward,
					(FogReveal->GetEndTime() - FogReveal->GetStartTime()) / PlaybackDuration);
			}
		}
		else if (Event == ETerRestPresentationEvent::Revealed || Event == ETerRestPresentationEvent::Aborted
			|| Event == ETerRestPresentationEvent::RestEnded)
		{
			ClearVisuals();
		}
	}
}

void UTerRestFogWidget::HandleCoverFinished()
{
	UObject* Session = ActiveSession.Get();
	if (Playback != EPlayback::Cover || !Session)
	{
		return;
	}
	Playback = EPlayback::Covered;
	if (UTerGameplayAbility_Rest* Rest = Cast<UTerGameplayAbility_Rest>(Session))
	{
		Rest->NotifyFogCovered();
	}
	else if (UTerGameplayAbility_Portal* Portal = Cast<UTerGameplayAbility_Portal>(Session))
	{
		Portal->NotifyFogCovered();
	}
}

void UTerRestFogWidget::HandleRevealFinished()
{
	UObject* Session = ActiveSession.Get();
	if (Playback != EPlayback::Reveal || !Session)
	{
		return;
	}
	Playback = EPlayback::None;
	if (UTerGameplayAbility_Rest* Rest = Cast<UTerGameplayAbility_Rest>(Session))
	{
		Rest->NotifyFogRevealed();
	}
	else if (UTerGameplayAbility_Portal* Portal = Cast<UTerGameplayAbility_Portal>(Session))
	{
		Portal->NotifyFogRevealed();
	}
}

void UTerRestFogWidget::NativeDestruct()
{
	PresentationListener.Unregister();
	PortalPresentationListener.Unregister();
	ClearVisuals();
	Super::NativeDestruct();
}
