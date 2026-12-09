#include "Player/TerPlayerController.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameModes/TerGameMode.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Player/TerPlayerTags.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveTags.h"
#include "UI/FrontEnd/TerConfirmDialogWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"

bool ATerPlayerController::SupportsSaveBeforeLeaving() const
{
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	const UTerExperienceManagerComponent* Experience = GameState ? GameState->FindComponentByClass<UTerExperienceManagerComponent>() : nullptr;
	if (!Experience || !Experience->IsExperienceLoaded() || !Experience->GetCurrentExperienceChecked()->bSupportsSaveRuntime)
	{
		return false;
	}

	// An isolated session (the boss challenge) leaves without saving instead of failing the save.
	const UGameInstance* GameInstance = GetGameInstance();
	const UTerSaveGameSubsystem* Save = GameInstance ? GameInstance->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	return !Save || !Save->IsRuntimeSaveIsolated();
}

bool ATerPlayerController::RequestLeaveGame(const ETerLeaveGameAction Action, const bool bSaveBeforeLeaving,
	UObject* RequestOwner, TSubclassOf<UTerConfirmDialogWidget> FailureDialogClass, const TSoftObjectPtr<UWorld> TitleMap)
{
	const ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr;
	if (bTransitionInputBlocked || (Mode && Mode->IsPlayerTransitionPending()))
	{
		return false;
	}
	if (!IsLocalController() || !HasAuthority() || IsActorBeingDestroyed() || bResettingLeaveGame || IsLeaveGamePending() || !IsValid(RequestOwner))
	{
		return false;
	}
	if (Action == ETerLeaveGameAction::ReturnToTitle && TitleMap.IsNull())
	{
		return false;
	}
	// Unknown/unloaded Experience is not an explicit opt-out from saving.
	if (bSaveBeforeLeaving)
	{
		const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
		const UTerExperienceManagerComponent* Experience = GameState ? GameState->FindComponentByClass<UTerExperienceManagerComponent>() : nullptr;
		if (!Experience || !Experience->IsExperienceLoaded())
		{
			return false;
		}
	}
	const bool bShouldSave = bSaveBeforeLeaving && SupportsSaveBeforeLeaving();
	if (bShouldSave && !FailureDialogClass)
	{
		return false;
	}
	LeaveGameOwner = RequestOwner;
	LeaveGamePawn = GetPawn();
	LeaveGameWorld = GetWorld();
	LeaveGameAction = Action;
	LeaveGameTitleMap = TitleMap;
	LeaveGameFailureDialogClass = FailureDialogClass;
	if (!bShouldSave)
	{
		SetLeaveGameState(ETerLeaveGameState::Proceeding);
		if (IsLeaveGamePending())
		{
			DeferLeaveGameResult(true);
		}
		return true;
	}
	// Register and publish the token before RequestAutoSaveWithId can reject synchronously.
	LeaveGameSaveRequestId = FGuid::NewGuid();
	const FGuid RequestId = LeaveGameSaveRequestId;
	LeaveGameSaveListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
		TerSaveTags::Message_SaveCompleted, this, &ThisClass::HandleLeaveGameSaveCompleted);
	SetLeaveGameState(ETerLeaveGameState::Saving);
	if (!IsLeaveGameContextValid() || LeaveGameSaveRequestId != RequestId)
	{
		if (IsLeaveGamePending())
		{
			ResetLeaveGame();
		}
		return false;
	}
	UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
	if (!Save || !Save->RequestAutoSaveWithId(RequestId))
	{
		if (LeaveGameSaveRequestId.IsValid())
		{
			DeferLeaveGameResult(false);
		}
	}
	return true;
}

void ATerPlayerController::CancelLeaveGame(UObject* RequestOwner)
{
	if (IsLeaveGamePending() && LeaveGameOwner.Get() == RequestOwner)
	{
		ResetLeaveGame();
	}
}

void ATerPlayerController::ResetLeaveGame()
{
	if (bResettingLeaveGame)
	{
		return;
	}
	TGuardValue<bool> ResetGuard(bResettingLeaveGame, true);
	LeaveGameSaveListener.Unregister();
	FTSTicker::GetCoreTicker().RemoveTicker(LeaveGameTicker);
	LeaveGameTicker.Reset();
	LeaveGameSaveRequestId.Invalidate();
	if (LeaveGameFailureDialog)
	{
		LeaveGameFailureDialog->OnDialogClosed.RemoveDynamic(this, &ThisClass::HandleLeaveGameFailureResult);
		LeaveGameFailureDialog->DeactivateWidget();
		LeaveGameFailureDialog = nullptr;
	}
	SetLeaveGameState(ETerLeaveGameState::Idle);
	LeaveGameOwner.Reset();
	LeaveGamePawn.Reset();
	LeaveGameWorld.Reset();
	LeaveGameFailureDialogClass = nullptr;
	LeaveGameTitleMap.Reset();
}

void ATerPlayerController::SetLeaveGameState(const ETerLeaveGameState State)
{
	if (LeaveGameState == State)
	{
		return;
	}
	LeaveGameState = State;
	if (ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr)
	{
		Mode->UpdateRespawnInput();
	}
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerLeaveGameStateMessage Message;
		Message.PlayerController = this;
		Message.RequestOwner = LeaveGameOwner.Get();
		Message.State = State;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_LeaveGame_StateChanged, Message);
	}
}

bool ATerPlayerController::IsLeaveGameContextValid() const
{
	return IsLeaveGamePending() && !IsActorBeingDestroyed() && IsLocalController() && LeaveGameOwner.IsValid()
		&& LeaveGameWorld.IsValid() && LeaveGameWorld.Get() == GetWorld()
		&& !LeaveGamePawn.IsStale() && LeaveGamePawn.Get() == GetPawn();
}

void ATerPlayerController::HandleLeaveGameSaveCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message)
{
	if (LeaveGameState != ETerLeaveGameState::Saving || !LeaveGameSaveRequestId.IsValid()
		|| Message.Operation != ETerSaveOperation::Save || Message.RequestId != LeaveGameSaveRequestId)
	{
		return;
	}
	DeferLeaveGameResult(Message.Result == ETerSaveOperationResult::Success);
}

void ATerPlayerController::DeferLeaveGameResult(const bool bSuccess)
{
	LeaveGameSaveListener.Unregister();
	LeaveGameSaveRequestId.Invalidate();
	bLeaveGameSaveSucceeded = bSuccess;
	FTSTicker::GetCoreTicker().RemoveTicker(LeaveGameTicker);
	// World timers stop while the pause menu is open. CoreTicker still runs, once on the next frame.
	LeaveGameTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickLeaveGameResult));
}

bool ATerPlayerController::TickLeaveGameResult(float DeltaTime)
{
	LeaveGameTicker.Reset();
	if (!IsLeaveGameContextValid())
	{
		ResetLeaveGame();
		return false;
	}
	if (!bLeaveGameSaveSucceeded)
	{
		SetLeaveGameState(ETerLeaveGameState::SaveFailed);
		if (!IsLeaveGameContextValid())
		{
			if (IsLeaveGamePending())
			{
				ResetLeaveGame();
			}
			return false;
		}
		UTerUIManagerSubsystem* Manager = GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>();
		LeaveGameFailureDialog = Manager ? Cast<UTerConfirmDialogWidget>(Manager->PushWidgetForPlayer(
			GetLocalPlayer(), UITags::UI_Layer_Modal, LeaveGameFailureDialogClass)) : nullptr;
		if (!LeaveGameFailureDialog)
		{
			ResetLeaveGame();
			return false;
		}
		FTerUIDialogDescriptor Descriptor;
		Descriptor.Header = NSLOCTEXT("Ter.LeaveGame", "SaveFailedHeader", "저장 실패");
		Descriptor.Body = LeaveGameAction == ETerLeaveGameAction::Quit
			? NSLOCTEXT("Ter.LeaveGame", "SaveFailedQuit", "진행 상황을 저장하지 못했습니다. 저장하지 않고 게임을 종료할까요?")
			: NSLOCTEXT("Ter.LeaveGame", "SaveFailedTitle", "진행 상황을 저장하지 못했습니다. 저장하지 않고 타이틀로 돌아갈까요?");
		Descriptor.ConfirmText = NSLOCTEXT("Ter.LeaveGame", "ContinueAnyway", "그래도 진행");
		Descriptor.CancelText = NSLOCTEXT("Ter.LeaveGame", "Cancel", "취소");
		LeaveGameFailureDialog->SetupDialog(Descriptor);
		LeaveGameFailureDialog->OnDialogClosed.AddUniqueDynamic(this, &ThisClass::HandleLeaveGameFailureResult);
		return false;
	}
	const ETerLeaveGameAction Action = LeaveGameAction;
	const TSoftObjectPtr<UWorld> TitleMap = LeaveGameTitleMap;
	// Release the input gate before closing menus; no transition occurs in a save/dialog callback.
	ResetLeaveGame();
	if (Action == ETerLeaveGameAction::Quit)
	{
		UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
	}
	else
	{
		ClosePauseMenu();
		UGameplayStatics::OpenLevelBySoftObjectPtr(this, TitleMap);
	}
	return false;
}

void ATerPlayerController::HandleLeaveGameFailureResult(const ETerUIDialogResult Result)
{
	if (LeaveGameFailureDialog)
	{
		LeaveGameFailureDialog->OnDialogClosed.RemoveDynamic(this, &ThisClass::HandleLeaveGameFailureResult);
	}
	LeaveGameFailureDialog = nullptr;
	if (Result == ETerUIDialogResult::Confirmed && IsLeaveGameContextValid())
	{
		SetLeaveGameState(ETerLeaveGameState::Proceeding);
		if (IsLeaveGameContextValid())
		{
			DeferLeaveGameResult(true);
		}
	}
	else
	{
		ResetLeaveGame();
	}
}
