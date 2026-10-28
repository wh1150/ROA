#include "Player/TerPlayerController.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameModes/TerGameMode.h"
#include "Player/TerRespawnTags.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"

namespace TerPlayerController_RespawnPrivate
{
	class FTransitionInputProcessor : public IInputProcessor
	{
	public:
		explicit FTransitionInputProcessor(ATerPlayerController* InController) : Controller(InController)
		{
		}

		virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override
		{
		}

		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent&) override { return IsBlocked(); }
		virtual bool HandleKeyUpEvent(FSlateApplication&, const FKeyEvent&) override { return IsBlocked(); }

		virtual bool HandleAnalogInputEvent(FSlateApplication&, const FAnalogInputEvent&) override
		{
			return IsBlocked();
		}

		virtual bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent&) override { return IsBlocked(); }

		virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent&) override
		{
			return IsBlocked();
		}

		virtual bool HandleMouseButtonUpEvent(FSlateApplication&, const FPointerEvent&) override { return IsBlocked(); }

		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication&, const FPointerEvent&) override
		{
			return IsBlocked();
		}

		virtual bool
		HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent&, const FPointerEvent*) override
		{
			return IsBlocked();
		}

	private:
		bool IsBlocked() const { return !GIsEditor && Controller.IsValid() && Controller->IsTransitionInputBlocked(); }
		TWeakObjectPtr<ATerPlayerController> Controller;
	};
}

bool ATerPlayerController::RequestRespawn()
{
	ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr;
	return Mode && Mode->RequestPlayerRespawn(this);
}

void ATerPlayerController::Input_Respawn()
{
	if (IsLocalController() && !IsTransitionInputBlocked())
	{
		if (ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr)
		{
			Mode->RequestPlayerRespawnFromInput(this);
		}
	}
}

ETerPlayerTransitionState ATerPlayerController::GetPlayerTransitionState() const
{
	const ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr;
	return Mode ? Mode->GetPlayerTransitionState() : ETerPlayerTransitionState::Idle;
}

void ATerPlayerController::PrepareForPlayerTransition()
{
	ClosePauseMenu();
	ReleaseRuntimeLoadPause();
	// Accepted respawn/load returns control to gameplay; montage/world timers require an unpaused world.
	SetPause(false);
	FlushPressedKeys();
}

void ATerPlayerController::SetTransitionInputBlocked(bool bBlocked)
{
	bTransitionInputBlocked = bBlocked;
	UpdateTransitionInputBlocker();
}

void ATerPlayerController::UpdateTransitionInputBlocker()
{
	if (ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr)
	{
		Mode->UpdateRespawnInput();
	}
	const bool bBlocked = IsTransitionInputBlocked();
	if (bBlocked != bTransitionIgnoredInput)
	{
		bTransitionIgnoredInput = bBlocked;
		SetIgnoreMoveInput(bBlocked);
		SetIgnoreLookInput(bBlocked);
		FlushPressedKeys();
		if (UTerPlayerAbilitySystemComponent* ASC = GetTerAbilitySystemComponent())
		{
			ASC->ResetActionInput();
		}
	}
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}
	if (bBlocked && !TransitionInputProcessor)
	{
		TransitionInputProcessor = MakeShared<TerPlayerController_RespawnPrivate::FTransitionInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(TransitionInputProcessor, 0);
	}
	else if (!bBlocked && TransitionInputProcessor)
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(TransitionInputProcessor);
		TransitionInputProcessor.Reset();
	}
}

bool ATerPlayerController::RequestScreenFade(bool bToBlack, float Duration)
{
	const ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr;
	if (bTransitionInputBlocked || (Mode && Mode->IsPlayerTransitionPending()))
	{
		return false;
	}
	return RequestScreenFadeInternal(bToBlack, Duration);
}

bool ATerPlayerController::RequestScreenFadeInternal(bool bToBlack, float Duration)
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!IsLocalController() || IsActorBeingDestroyed() || !Viewport || !FSlateApplication::IsInitialized()
		|| IsScreenFadeActive() || !FMath::IsFinite(Duration) || Duration < 0.0f)
	{
		return false;
	}
	if (!ScreenFadeWidget)
	{
		ScreenFadeWidget = SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor_Lambda([WeakThis = TWeakObjectPtr<ATerPlayerController>(this)]()
			{
				return FLinearColor(0.0f, 0.0f, 0.0f, WeakThis.IsValid() ? WeakThis->ScreenFadeAlpha : 0.0f);
			})
			.Visibility(EVisibility::HitTestInvisible);
		// CommonLoadingScreen defaults to 10000. This layer bridges its dismissal without exposing the world.
		Viewport->AddViewportWidgetContent(ScreenFadeWidget.ToSharedRef(), 20000);
	}
	ScreenFadeFrom = ScreenFadeAlpha;
	ScreenFadeTo = bToBlack ? 1.0f : 0.0f;
	ScreenFadeDuration = Duration;
	ScreenFadeStartedAt = FPlatformTime::Seconds();
	ScreenFadeTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::TickScreenFade));
	UpdateTransitionInputBlocker();
	return true;
}

bool ATerPlayerController::TickScreenFade(float DeltaTime)
{
	if (!GetWorld() || !GetWorld()->GetGameViewport() || GetWorld()->bIsTearingDown || IsActorBeingDestroyed())
	{
		CancelScreenFadeInternal();
		return false;
	}
	const float Progress = ScreenFadeDuration > 0.0f
		                       ? FMath::Clamp(
			                       static_cast<float>((FPlatformTime::Seconds() - ScreenFadeStartedAt) /
				                       ScreenFadeDuration), 0.0f, 1.0f)
		                       : 1.0f;
	ScreenFadeAlpha = FMath::Lerp(ScreenFadeFrom, ScreenFadeTo, Progress);
	if (Progress < 1.0f)
	{
		return true;
	}
	ScreenFadeTicker.Reset();
	if (ScreenFadeAlpha == 0.0f && ScreenFadeWidget)
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(ScreenFadeWidget.ToSharedRef());
		ScreenFadeWidget.Reset();
	}
	UpdateTransitionInputBlocker();
	BroadcastScreenFade(false);
	return false;
}

void ATerPlayerController::CancelScreenFade()
{
	const ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr;
	if (bTransitionInputBlocked || (Mode && Mode->IsPlayerTransitionPending()))
	{
		return;
	}
	CancelScreenFadeInternal();
}

void ATerPlayerController::CancelScreenFadeInternal()
{
	const bool bHadFade = IsScreenFadeActive() || ScreenFadeWidget.IsValid();
	FTSTicker::GetCoreTicker().RemoveTicker(ScreenFadeTicker);
	ScreenFadeTicker.Reset();
	if (ScreenFadeWidget)
	{
		if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
		{
			Viewport->RemoveViewportWidgetContent(ScreenFadeWidget.ToSharedRef());
		}
		ScreenFadeWidget.Reset();
	}
	ScreenFadeAlpha = 0.0f;
	UpdateTransitionInputBlocker();
	if (bHadFade)
	{
		BroadcastScreenFade(true);
	}
}

void ATerPlayerController::BroadcastScreenFade(bool bCancelled)
{
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerScreenFadeMessage Message;
		Message.PlayerController = this;
		Message.bCovered = IsScreenCovered();
		Message.bCancelled = bCancelled;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerRespawnTags::Message_ScreenFade_Completed, Message);
	}
}
