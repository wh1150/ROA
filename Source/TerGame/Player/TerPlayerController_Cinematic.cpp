#include "Player/TerPlayerController.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "HAL/IConsoleManager.h"
#include "Player/Input/TerInputConfig.h"
#include "Player/TerPlayerTags.h"
#include "TimerManager.h"
#include "UnrealClient.h"

namespace TerPlayerController_CinematicPrivate
{
#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<int32> CVarCinematicDebug(
		TEXT("Ter.Cinematic.Debug"),
		0,
		TEXT("Show local cinematic skip state and hold progress. 0: off, 1: on."),
		ECVF_Cheat);
#endif
}

void ATerPlayerController::InitializeCinematicInput()
{
	if (IsLocalController())
	{
#if !UE_BUILD_SHIPPING
		CinematicDebugConsoleSink = IConsoleManager::Get().RegisterConsoleVariableSink_Handle(
			FConsoleCommandDelegate::CreateUObject(this, &ThisClass::RefreshCinematicDebugDisplay));
		RefreshCinematicDebugDisplay();
#endif
		if (UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(GetGameInstance()))
		{
			CinematicStateListener = Messages->RegisterListener<FTerCinematicSkipStateRequest>(
				TerPlayerTags::Message_CinematicSkip_Request, this, &ThisClass::HandleCinematicStateRequest);
		}
	}
}

void ATerPlayerController::ShutdownCinematicInput()
{
	bCinematicShuttingDown = true;
#if !UE_BUILD_SHIPPING
	IConsoleManager::Get().UnregisterConsoleVariableSink_Handle(CinematicDebugConsoleSink);
	CinematicDebugConsoleSink = FConsoleVariableSinkHandle();
#endif
	RefreshCinematicDebugDisplay();
	CinematicStateListener.Unregister();
	if (CinematicRequestId.IsValid())
	{
		ReleaseCinematic(CinematicOwner.Get(), CinematicRequestId);
	}
}

bool ATerPlayerController::TryAcquireCinematic(
	UObject* CinematicRequester, FGuid SessionId, FGuid RequestId, FTerCanSkipCinematic CanSkip, FTerRequestCinematicSkip RequestSkip)
{
	if (!IsLocalController() || bCinematicShuttingDown || CinematicRequestId.IsValid()
		|| !IsValid(CinematicRequester) || !SessionId.IsValid() || !RequestId.IsValid()
		|| !CanSkip.IsBound() || !RequestSkip.IsBound())
	{
		return false;
	}

	CinematicOwner = CinematicRequester;
	CinematicSessionId = SessionId;
	CinematicRequestId = RequestId;
	CanSkipCinematic = MoveTemp(CanSkip);
	RequestCinematicSkip = MoveTemp(RequestSkip);
	bCinematicSkipRequested = false;
	return true;
}

void ATerPlayerController::NotifyCinematicReadinessChanged(const UObject* Requester, FGuid RequestId)
{
	if (OwnsCinematic(Requester, RequestId))
	{
		PublishCinematicSkipState();
	}
}

bool ATerPlayerController::OwnsCinematic(const UObject* CinematicRequester, FGuid RequestId) const
{
	return CinematicRequestId.IsValid() && CinematicRequestId == RequestId && CinematicOwner.Get() == CinematicRequester;
}

void ATerPlayerController::SetCinematicInputActive(const UObject* CinematicRequester, FGuid RequestId, bool bActive)
{
	if (!OwnsCinematic(CinematicRequester, RequestId))
	{
		return;
	}

	if (bActive && !bCinematicInputBlocked)
	{
		if (UTerDialoguePlaybackSubsystem* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>())
		{
			Playback->ClearEventLinesForPlayer(this);
		}
		if (!OwnsCinematic(CinematicRequester, RequestId))
		{
			return;
		}
	}

	bCinematicInputBlocked = bActive;
	if (!bActive)
	{
		bCinematicPromptVisible = false;
		ResetCinematicHold();
	}
	UpdateTransitionInputBlocker();
	if (!bActive && !bCinematicShuttingDown)
	{
		RefreshDeathPresentation();
	}
	PublishCinematicSkipState();
}

void ATerPlayerController::ReleaseCinematic(const UObject* CinematicRequester, FGuid RequestId)
{
	if (!OwnsCinematic(CinematicRequester, RequestId))
	{
		return;
	}

	FTerCinematicSkipState EndedState;
	EndedState.Player = this;
	EndedState.SessionId = CinematicSessionId;
	EndedState.RequestId = CinematicRequestId;
	EndedState.HoldDuration = CinematicSkipHoldDuration;
	GetWorldTimerManager().ClearTimer(CinematicHoldTimer);
	CinematicHeldKey = FKey();
	CinematicOwner.Reset();
	CinematicSessionId.Invalidate();
	CinematicRequestId.Invalidate();
	CanSkipCinematic.Unbind();
	RequestCinematicSkip.Unbind();
	bCinematicInputBlocked = false;
	bCinematicPromptVisible = false;
	bCinematicSkipRequested = false;
	UpdateTransitionInputBlocker();
	if (!bCinematicShuttingDown)
	{
		RefreshDeathPresentation();
	}

	if (UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(GetGameInstance()))
	{
		Messages->BroadcastMessage(TerPlayerTags::Message_CinematicSkip_Changed, EndedState);
	}
}

bool ATerPlayerController::IsCinematicInputAvailable() const
{
	if (!bCinematicInputBlocked || !CinematicOwner.IsValid() || bCinematicSkipRequested
		|| bLoadingInputBlocked || bTransitionInputBlocked || IsScreenFadeActive() || ScreenFadeAlpha > 0.0f
		|| !GetWorld() || GetWorld()->IsPaused())
	{
		return false;
	}

	const UGameViewportClient* Viewport = GetGameInstance() ? GetGameInstance()->GetGameViewportClient() : nullptr;
	return Viewport && Viewport->Viewport && Viewport->Viewport->HasFocus()
		&& (!FSlateApplication::IsInitialized() || FSlateApplication::Get().IsActive());
}

void ATerPlayerController::HandleCinematicKey(FKey Key, EInputEvent Event)
{
	if (Event == IE_Released && Key == CinematicHeldKey)
	{
		ResetCinematicHold();
		return;
	}
	if (!IsCinematicInputAvailable() || !CanSkipCinematic.IsBound() || !CanSkipCinematic.Execute())
	{
		ResetCinematicHold();
		return;
	}
	if (Event != IE_Pressed || !Key.IsValid() || Key.IsAnalog())
	{
		return;
	}

	bCinematicPromptVisible = true;
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const UEnhancedInputLocalPlayerSubsystem* Input = LocalPlayer
		? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!CinematicHeldKey.IsValid() && Input && InputConfig)
	{
		for (const FTerInputAction& Action : InputConfig->NativeInputActions)
		{
			if (Action.InputTag == TerPlayerTags::Input_CinematicSkip && Action.InputAction
				&& Input->QueryKeysMappedToAction(Action.InputAction).Contains(Key))
			{
				CinematicHeldKey = Key;
				CinematicHoldStartedAt = FPlatformTime::Seconds();
				GetWorldTimerManager().SetTimer(CinematicHoldTimer, this, &ThisClass::UpdateCinematicHold, 1.0f / 30.0f, true);
				break;
			}
		}
	}
	PublishCinematicSkipState();
}

void ATerPlayerController::ResetCinematicHold()
{
	const bool bWasHolding = CinematicHeldKey.IsValid();
	CinematicHeldKey = FKey();
	GetWorldTimerManager().ClearTimer(CinematicHoldTimer);
	if (bWasHolding)
	{
		PublishCinematicSkipState();
	}
}

void ATerPlayerController::UpdateCinematicHold()
{
	if (!IsCinematicInputAvailable() || !CanSkipCinematic.IsBound() || !CanSkipCinematic.Execute())
	{
		ResetCinematicHold();
		return;
	}

	const double Duration = FMath::IsFinite(CinematicSkipHoldDuration)
		? FMath::Max(CinematicSkipHoldDuration, 0.01f) : 3.0f;
	if (FPlatformTime::Seconds() - CinematicHoldStartedAt >= Duration)
	{
		// Copy before dispatch; a synchronous skip can release this lease and start the next Action.
		const FTerRequestCinematicSkip Skip = RequestCinematicSkip;
		const TWeakObjectPtr<UObject> RequestedOwner = CinematicOwner;
		const FGuid RequestedId = CinematicRequestId;
		bCinematicSkipRequested = true;
		CinematicHeldKey = FKey();
		GetWorldTimerManager().ClearTimer(CinematicHoldTimer);
		const bool bAccepted = Skip.IsBound() && Skip.Execute();
		if (!bAccepted && OwnsCinematic(RequestedOwner.Get(), RequestedId))
		{
			bCinematicSkipRequested = false;
			PublishCinematicSkipState();
		}
		return;
	}
	PublishCinematicSkipState();
}

FTerCinematicSkipState ATerPlayerController::GetCinematicSkipState() const
{
	FTerCinematicSkipState State;
	State.Player = const_cast<ATerPlayerController*>(this);
	State.SessionId = CinematicSessionId;
	State.RequestId = CinematicRequestId;
	State.bActive = bCinematicInputBlocked;
	State.bCanSkip = IsCinematicInputAvailable() && CanSkipCinematic.IsBound() && CanSkipCinematic.Execute();
	State.bShowPrompt = bCinematicPromptVisible && State.bCanSkip;
	State.HoldDuration = FMath::IsFinite(CinematicSkipHoldDuration)
		? FMath::Max(CinematicSkipHoldDuration, 0.01f) : 3.0f;
	if (CinematicHeldKey.IsValid() && State.bCanSkip)
	{
		State.HoldProgress = static_cast<float>(FMath::Clamp(
			(FPlatformTime::Seconds() - CinematicHoldStartedAt) / State.HoldDuration, 0.0, 1.0));
	}
	return State;
}

void ATerPlayerController::PublishCinematicSkipState()
{
	if (UGameplayMessageSubsystem* Messages = UGameInstance::GetSubsystem<UGameplayMessageSubsystem>(GetGameInstance()))
	{
		const FTerCinematicSkipState State = GetCinematicSkipState();
		Messages->BroadcastMessage(TerPlayerTags::Message_CinematicSkip_Changed, State);
	}
}

void ATerPlayerController::HandleCinematicStateRequest(FGameplayTag Channel, const FTerCinematicSkipStateRequest& Request)
{
	if (Request.Player == this)
	{
		PublishCinematicSkipState();
	}
}

void ATerPlayerController::RefreshCinematicDebugDisplay()
{
#if !UE_BUILD_SHIPPING
	if (!bCinematicShuttingDown && IsLocalController()
		&& TerPlayerController_CinematicPrivate::CVarCinematicDebug.GetValueOnGameThread() != 0)
	{
		if (!GetWorldTimerManager().IsTimerActive(CinematicDebugTimer))
		{
			GetWorldTimerManager().SetTimer(CinematicDebugTimer, this, &ThisClass::UpdateCinematicDebugDisplay, 0.1f, true);
		}
		UpdateCinematicDebugDisplay();
		return;
	}

	GetWorldTimerManager().ClearTimer(CinematicDebugTimer);
	if (GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(reinterpret_cast<uint64>(this));
	}
#endif
}

void ATerPlayerController::UpdateCinematicDebugDisplay()
{
#if !UE_BUILD_SHIPPING
	if (bCinematicShuttingDown || TerPlayerController_CinematicPrivate::CVarCinematicDebug.GetValueOnGameThread() == 0)
	{
		RefreshCinematicDebugDisplay();
		return;
	}
	if (!GEngine)
	{
		return;
	}

	const FTerCinematicSkipState State = GetCinematicSkipState();
	FString MappedKeys;
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const UEnhancedInputLocalPlayerSubsystem* Input = LocalPlayer
		? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (Input && InputConfig)
	{
		for (const FTerInputAction& Action : InputConfig->NativeInputActions)
		{
			if (Action.InputTag != TerPlayerTags::Input_CinematicSkip || !Action.InputAction)
			{
				continue;
			}
			for (const FKey& Key : Input->QueryKeysMappedToAction(Action.InputAction))
			{
				if (!MappedKeys.IsEmpty())
				{
					MappedKeys += TEXT(", ");
				}
				MappedKeys += Key.ToString();
			}
		}
	}
	if (MappedKeys.IsEmpty())
	{
		MappedKeys = TEXT("NONE - check InputConfig / active IMC");
	}

	const FString Text = FString::Printf(
		TEXT("[Cinematic Skip] Lease=%d Active=%d CanSkip=%d Prompt=%d SkipRequested=%d\n")
		TEXT("Hold: %.2f / %.2f s (%.0f%%) HeldKey=%s\n")
		TEXT("Mapped skip keys: %s\nSession=%s Request=%s"),
		CinematicRequestId.IsValid(), State.bActive, State.bCanSkip, State.bShowPrompt, bCinematicSkipRequested,
		State.HoldProgress * State.HoldDuration, State.HoldDuration, State.HoldProgress * 100.0f,
		*CinematicHeldKey.ToString(), *MappedKeys,
		*State.SessionId.ToString(), *State.RequestId.ToString());
	FColor Color = FColor::Yellow;
	if (State.bCanSkip)
	{
		Color = FColor::Green;
	}
	GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), 0.25f, Color, Text, false);
#endif
}
