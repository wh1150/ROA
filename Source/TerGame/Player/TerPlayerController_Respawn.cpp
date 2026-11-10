#include "Player/TerPlayerController.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "LoadingScreenManager.h"
#include "UnrealClient.h"
#include "Widgets/SViewport.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameModes/TerGameMode.h"
#include "Player/TerRespawnTags.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "UI/Death/TerDeathScreenWidget.h"
#include "UI/Death/TerRebootWidget.h"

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

		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override
		{
			if ((GIsEditor && Event.GetKey() == EKeys::Escape) || !IsBlocked())
			{
				return false;
			}
			Controller->HandleCinematicKey(Event.GetKey(), Event.IsRepeat() ? IE_Repeat : IE_Pressed);
			return true;
		}

		virtual bool HandleKeyUpEvent(FSlateApplication&, const FKeyEvent& Event) override
		{
			if ((GIsEditor && Event.GetKey() == EKeys::Escape) || !IsBlocked())
			{
				return false;
			}
			Controller->HandleCinematicKey(Event.GetKey(), IE_Released);
			return true;
		}

		virtual bool HandleAnalogInputEvent(FSlateApplication&, const FAnalogInputEvent&) override
		{
			return IsBlocked();
		}

		virtual bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent& Event) override { return IsPointerBlocked(Event); }

		virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& Event) override
		{
			if (!IsPointerBlocked(Event))
			{
				return false;
			}
			Controller->HandleCinematicKey(Event.GetEffectingButton(), IE_Pressed);
			return true;
		}

		virtual bool HandleMouseButtonUpEvent(FSlateApplication&, const FPointerEvent& Event) override
		{
			if (!IsPointerBlocked(Event))
			{
				return false;
			}
			Controller->HandleCinematicKey(Event.GetEffectingButton(), IE_Released);
			return true;
		}

		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication&, const FPointerEvent& Event) override
		{
			if (!IsPointerBlocked(Event))
			{
				return false;
			}
			Controller->HandleCinematicKey(Event.GetEffectingButton(), IE_Pressed);
			return true;
		}

		virtual bool
		HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent& Event, const FPointerEvent*) override
		{
			return IsPointerBlocked(Event);
		}

	private:
		bool IsPointerBlocked(const FPointerEvent& Event) const
		{
			if (!IsBlocked()) return false;
			const UGameViewportClient* Viewport = Controller->GetGameInstance()->GetGameViewportClient();
			const TSharedPtr<SViewport> Widget = Viewport->GetGameViewportWidget();
			return !GIsEditor || (Widget && Widget->GetCachedGeometry().IsUnderLocation(Event.GetScreenSpacePosition()));
		}
		bool IsBlocked() const
		{
			if (!Controller.IsValid() || !Controller->IsTransitionInputBlocked()) return false;
			const UGameInstance* Instance = Controller->GetGameInstance();
			const ULoadingScreenManager* Loading = Instance ? Instance->GetSubsystem<ULoadingScreenManager>() : nullptr;
			if (Loading && !Loading->GetLoadingFailure().IsEmpty()) return false;
			const UGameViewportClient* Viewport = Instance ? Instance->GetGameViewportClient() : nullptr;
			return Viewport && (!GIsEditor || (Viewport->Viewport && Viewport->Viewport->HasFocus()));
		}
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
	if (!bBlocked) RefreshDeathPresentation();
}

void ATerPlayerController::SetAreaTransitionInputBlocked(UObject* Requester, bool bBlocked)
{
	if (bBlocked && IsValid(Requester) && (!AreaTransitionInputOwner.IsValid() || AreaTransitionInputOwner == Requester))
	{
		AreaTransitionInputOwner = Requester;
	}
	else if (!bBlocked && AreaTransitionInputOwner == Requester)
	{
		AreaTransitionInputOwner.Reset();
	}
	UpdateTransitionInputBlocker();
	if (!bBlocked)
	{
		RefreshDeathPresentation();
	}
}

bool ATerPlayerController::HasCinematicOwner() const
{
	return CinematicOwner.IsValid();
}

void ATerPlayerController::UpdateTransitionInputBlocker()
{
	if (bLoadingInputBlocked || bTransitionInputBlocked || IsScreenFadeActive() || ScreenFadeAlpha > 0.0f)
	{
		ResetCinematicHold();
	}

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

bool ATerPlayerController::RequestScreenFadeInternal(bool bToBlack, float Duration, bool bDeathPresentation)
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!IsLocalController() || IsActorBeingDestroyed() || !Viewport || !FSlateApplication::IsInitialized()
		|| IsScreenFadeActive() || !FMath::IsFinite(Duration) || Duration < 0.0f)
	{
		return false;
	}
	if (ScreenFadeWidget)
	{
		Viewport->RemoveViewportWidgetContent(ScreenFadeWidget.ToSharedRef());
		ScreenFadeWidget.Reset();
	}
	const UTerDeathScreenWidget* Style = bDeathPresentation ? DeathScreen.Get() : nullptr;
	if (bDeathPresentation)
	{
		UTerRebootWidget* Presentation = RebootWidget.Get();
		if (!Style || !Presentation || !Presentation->BeginTransition(bToBlack, Style)) return false;
		bDeathTransitionPresentation = true;
		Presentation->SetTransitionProgress(ScreenFadeAlpha);
		if (bToBlack)
		{
			const float Speed = FMath::IsFinite(Style->EffectSpeed) ? FMath::Clamp(Style->EffectSpeed, 0.25f, 4.0f) : 1.0f;
			Duration = FMath::Clamp(Style->TVOffDuration / Speed, 0.1f, 5.0f);
			RemoveDeathScreen();
		}
		else
		{
			Duration = FMath::IsFinite(Style->RebootDuration) ? FMath::Clamp(Style->RebootDuration, 0.1f, 5.0f) : 2.0f;
		}
	}
	else
	{
		bDeathTransitionPresentation = false;
		if (UTerRebootWidget* Presentation = RebootWidget.Get()) Presentation->EndTransition();
		// Generic load fades retain their existing viewport cover; death UI belongs to FrontEnd.
		ScreenFadeWidget = SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor_Lambda([WeakThis = TWeakObjectPtr<ATerPlayerController>(this)]()
			{
				return FLinearColor(0.0f, 0.0f, 0.0f, WeakThis.IsValid() ? WeakThis->ScreenFadeAlpha : 0.0f);
			})
			.Visibility(EVisibility::HitTestInvisible);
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
	if (bDeathTransitionPresentation)
	{
		if (UTerRebootWidget* Presentation = RebootWidget.Get()) Presentation->SetTransitionProgress(ScreenFadeAlpha);
	}
	if (Progress < 1.0f)
	{
		return true;
	}
	ScreenFadeTicker.Reset();
	if (ScreenFadeAlpha == 0.0f && bDeathTransitionPresentation)
	{
		if (UTerRebootWidget* Presentation = RebootWidget.Get()) Presentation->EndTransition();
		bDeathTransitionPresentation = false;
	}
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
	const bool bHadFade = IsScreenFadeActive() || ScreenFadeWidget.IsValid() || bDeathTransitionPresentation;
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
	if (UTerRebootWidget* Presentation = RebootWidget.Get()) Presentation->EndTransition();
	bDeathTransitionPresentation = false;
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
