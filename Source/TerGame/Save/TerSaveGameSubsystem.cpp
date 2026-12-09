// Copyright Epic Games, Inc. All Rights Reserved.

#include "Save/TerSaveGameSubsystem.h"

#include "Async/Async.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/StreamableManager.h"
#include "System/TerAssetManager.h"
#include "LoadingScreenManager.h"
#include "Dom/JsonObject.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Save/TerSaveSectionParticipant.h"
#include "Save/TerSaveTags.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSaveGameSubsystem)

namespace TerSaveGame
{
	constexpr int32 FormatVersion = 1;
	constexpr int32 MaxManualSlots = 10;
	const TCHAR* AutoSaveSlotName = TEXT("AutoSave");

	UTerSaveGameSubsystem* GetSaveSubsystem(UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	}

	void LogConsoleUsage(const TCHAR* Command, const TCHAR* Usage)
	{
		UE_LOG(LogTer, Warning, TEXT("%s usage: %s"), Command, Usage);
	}

	void SaveCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() > 1)
		{
			LogConsoleUsage(TEXT("Ter.SaveGame.Save"), TEXT("Ter.SaveGame.Save [SlotIndex]"));
			return;
		}

		if (UTerSaveGameSubsystem* SaveSubsystem = GetSaveSubsystem(World))
		{
			if (Args.IsEmpty())
			{
				SaveSubsystem->RequestManualSaveForDebug();
				return;
			}

			int32 SlotIndex = INDEX_NONE;
			if (!LexTryParseString(SlotIndex, *Args[0]))
			{
				LogConsoleUsage(TEXT("Ter.SaveGame.Save"), TEXT("Ter.SaveGame.Save [SlotIndex]"));
				return;
			}

			SaveSubsystem->RequestManualSaveForDebug(SlotIndex);
		}
	}

	void AutoSaveCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (!Args.IsEmpty())
		{
			LogConsoleUsage(TEXT("Ter.SaveGame.SaveAuto"), TEXT("Ter.SaveGame.SaveAuto"));
			return;
		}

		if (UTerSaveGameSubsystem* SaveSubsystem = GetSaveSubsystem(World))
		{
			SaveSubsystem->RequestAutoSave();
		}
	}

	void LoadCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() != 1)
		{
			LogConsoleUsage(TEXT("Ter.SaveGame.Load"), TEXT("Ter.SaveGame.Load <SlotName>"));
			return;
		}

		if (UTerSaveGameSubsystem* SaveSubsystem = GetSaveSubsystem(World))
		{
			SaveSubsystem->LoadSaveForDebug(Args[0]);
		}
	}

	void DumpCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() != 1)
		{
			LogConsoleUsage(TEXT("Ter.SaveGame.Dump"), TEXT("Ter.SaveGame.Dump <SlotName>"));
			return;
		}

		if (UTerSaveGameSubsystem* SaveSubsystem = GetSaveSubsystem(World))
		{
			SaveSubsystem->DumpSave(Args[0]);
		}
	}

#if !UE_BUILD_SHIPPING
	FAutoConsoleCommandWithWorldAndArgs SaveConsoleCommand(
		TEXT("Ter.SaveGame.Save"),
		TEXT("Creates the next empty managed save, or overwrites the specified slot index."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SaveCommand));

	FAutoConsoleCommandWithWorldAndArgs AutoSaveConsoleCommand(
		TEXT("Ter.SaveGame.SaveAuto"),
		TEXT("Overwrites the Ter development automatic save."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AutoSaveCommand));

	FAutoConsoleCommandWithWorldAndArgs LoadConsoleCommand(
		TEXT("Ter.SaveGame.Load"),
		TEXT("Accepts a Ter save load by slot name, then executes behind the loading screen. Results are reported by message/log."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LoadCommand));

	FAutoConsoleCommandWithWorldAndArgs DumpConsoleCommand(
		TEXT("Ter.SaveGame.Dump"),
		TEXT("Logs the JSON of a Ter development save by slot name."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&DumpCommand));

#endif
}

bool UTerSaveGameSubsystem::RequestManualSave()
{
	return RequestSave({ ETerSaveReason::Manual, FString(), TerSaveTags::Reason_Save_Manual, TerSaveTags::Reason_Save_Manual });
}

bool UTerSaveGameSubsystem::RequestManualSaveToSlot(const int32 SlotIndex)
{
	return RequestManualSaveToSlotInternal(SlotIndex, TerSaveTags::Reason_Save_Manual);
}

bool UTerSaveGameSubsystem::RequestManualSaveForDebug(const int32 SlotIndex)
{
	if (SlotIndex == INDEX_NONE)
	{
		return RequestSave({ ETerSaveReason::Manual, FString(), TerSaveTags::Reason_Debug, TerSaveTags::Reason_Save_Manual });
	}

	return RequestManualSaveToSlotInternal(SlotIndex, TerSaveTags::Reason_Debug);
}

bool UTerSaveGameSubsystem::RequestManualSaveToSlotInternal(const int32 SlotIndex, const FGameplayTag RequestReason)
{
	const FString SlotName = GetManualSlotName(SlotIndex);
	if (SlotName.IsEmpty())
	{
		FTerSaveOperationCompletedMessage Message;
		Message.Operation = ETerSaveOperation::Save;
		Message.Result = ETerSaveOperationResult::Rejected;
		Message.SlotIndex = SlotIndex;
		Message.RequestReason = RequestReason;
		Message.SaveDataReason = TerSaveTags::Reason_Save_Manual;
		Message.FailureReason = ETerSaveFailureReason::InvalidSlot;
		Message.DiagnosticMessage = FString::Printf(TEXT("Manual save slot index %d is outside the supported range."), SlotIndex);
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame: %s"), *Message.DiagnosticMessage);
		BroadcastSaveOperationCompleted(Message);
		return false;
	}

	return RequestSave({ ETerSaveReason::Manual, SlotName, RequestReason, TerSaveTags::Reason_Save_Manual });
}

void UTerSaveGameSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	bDeinitialized = false;
	Collection.InitializeDependency<ULoadingScreenManager>();
	WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddUObject(this, &ThisClass::HandleWorldCleanup);
}

void UTerSaveGameSubsystem::Deinitialize()
{
	bDeinitialized = true;
	FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
	ClearRuntimeLoad();
	RuntimeOwner.Reset();
	PendingLoadSlotName.Reset();
	PendingSaveRequest.Reset();
	LastPendingLoadFailure.Reset();
	SaveSectionParticipants.Reset();
	Super::Deinitialize();
}

bool UTerSaveGameSubsystem::RegisterSaveSectionParticipant(UObject* Participant)
{
	if (!IsValid(Participant) || !Participant->GetClass()->ImplementsInterface(UTerSaveSectionParticipant::StaticClass()))
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame could not register an invalid save section participant."));
		return false;
	}

	ITerSaveSectionParticipant* SaveSectionParticipant = Cast<ITerSaveSectionParticipant>(Participant);
	check(SaveSectionParticipant);
	const FName Category = SaveSectionParticipant->GetSaveCategory();
	const FName Section = SaveSectionParticipant->GetSaveSectionName();
	if (!IsValidSaveSectionName(Category) || !IsValidSaveSectionName(Section) || SaveSectionParticipant->GetSaveSectionVersion() < 1)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame rejected invalid section registration '%s.%s'."), *Category.ToString(), *Section.ToString());
		return false;
	}

	RemoveInvalidSaveSectionParticipants();
	const FString Key = MakeSaveSectionKey(Category, Section);
	for (const FRegisteredSaveSection& RegisteredSection : SaveSectionParticipants)
	{
		if (RegisteredSection.Category == Category && RegisteredSection.Section == Section)
		{
			UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame rejected duplicate section registration '%s'."), *Key);
			return false;
		}
	}

	SaveSectionParticipants.Add({ Category, Section, Participant });
	return true;
}

void UTerSaveGameSubsystem::UnregisterSaveSectionParticipant(UObject* Participant)
{
	SaveSectionParticipants.RemoveAll([Participant](const FRegisteredSaveSection& RegisteredSection)
	{
		return !RegisteredSection.Participant.IsValid() || RegisteredSection.Participant.Get() == Participant;
	});
}

bool UTerSaveGameSubsystem::IsSaveSectionParticipantRegistered(const UObject* Participant) const
{
	return IsValid(Participant) && SaveSectionParticipants.ContainsByPredicate([Participant](const FRegisteredSaveSection& RegisteredSection)
	{
		return RegisteredSection.Participant.Get() == Participant;
	});
}

bool UTerSaveGameSubsystem::BeginRuntime(UObject* InRuntimeOwner, const bool bIsolateFromSaveData)
{
	if (!IsValid(InRuntimeOwner))
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame could not open a runtime without a valid owner."));
		return false;
	}
	if (RuntimeOwner.IsValid())
	{
		return RuntimeOwner.Get() == InRuntimeOwner;
	}

	RuntimeOwner = InRuntimeOwner;
	bRuntimeSaveIsolated = bIsolateFromSaveData;
	if (bRuntimeSaveIsolated)
	{
		if (PendingLoadSlotName.IsSet())
		{
			UE_LOG(LogTer, Log, TEXT("Ter.SaveGame isolated runtime ignored the queued load of '%s'."), *PendingLoadSlotName.GetValue());
			PendingLoadSlotName.Reset();
		}

		return true;
	}

	if (!PendingLoadSlotName.IsSet())
	{
		return true;
	}

	const FString SlotName = PendingLoadSlotName.GetValue();
	PendingLoadSlotName.Reset();
	LastPendingLoadFailure.Reset();
	bCapturingPendingLoadFailure = true;
	bRuntimeLoadFromQueue = true;
	const bool bLoadSucceeded = RequestRuntimeLoad(SlotName, TerSaveTags::Reason_Load_UserSelection);
	bCapturingPendingLoadFailure = false;
	if (bLoadSucceeded)
	{
		return true;
	}
	if (!LastPendingLoadFailure.IsSet())
	{
		FTerSaveOperationCompletedMessage Failure;
		Failure.Operation = ETerSaveOperation::Load;
		Failure.Result = ETerSaveOperationResult::Failed;
		Failure.SlotName = SlotName;
		Failure.SlotIndex = GetManualSlotIndex(SlotName);
		Failure.RequestReason = TerSaveTags::Reason_Load_UserSelection;
		Failure.DiagnosticMessage = TEXT("Queued load failed without a detailed completion message.");
		LastPendingLoadFailure = MoveTemp(Failure);
	}

	RuntimeOwner.Reset();
	bRuntimeLoadFromQueue = false;
	OnPendingLoadFailed.Broadcast(SlotName);
	return false;
}

void UTerSaveGameSubsystem::EndRuntime(UObject* InRuntimeOwner)
{
	if (RuntimeOwner.Get() == InRuntimeOwner)
	{
		RuntimeOwner.Reset();
		bRuntimeSaveIsolated = false;
		CancelRuntimeLoad();
		if (PendingSaveRequest.IsSet())
		{
			const FPendingSaveRequest RejectedRequest = PendingSaveRequest.GetValue();
			PendingSaveRequest.Reset();
			RejectRuntimeNotReady(ETerSaveOperation::Save, RejectedRequest.SlotName, RejectedRequest.RequestReason, RejectedRequest.SaveDataReason, RejectedRequest.RequestId);
		}
	}
}

bool UTerSaveGameSubsystem::RequestLoadForNextRuntime(const FString& SlotName)
{
	if (!IsValidSlotName(SlotName))
	{
		FTerSaveOperationCompletedMessage CompletionMessage;
		CompletionMessage.Operation = ETerSaveOperation::Load;
		CompletionMessage.Result = ETerSaveOperationResult::Rejected;
		CompletionMessage.SlotName = SlotName;
		CompletionMessage.SlotIndex = GetManualSlotIndex(SlotName);
		CompletionMessage.RequestReason = TerSaveTags::Reason_Load_UserSelection;
		CompletionMessage.FailureReason = ETerSaveFailureReason::InvalidSlot;
		CompletionMessage.DiagnosticMessage = FString::Printf(TEXT("Slot name '%s' is invalid. Use only letters, numbers, '_' and '-'."), *SlotName);
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame: %s"), *CompletionMessage.DiagnosticMessage);
		BroadcastSaveOperationCompleted(CompletionMessage);
		return false;
	}
	if (IsRuntimeReady())
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame rejected queued load for '%s' because a runtime is already active."), *SlotName);
		return false;
	}

	PendingLoadSlotName = SlotName;
	LastPendingLoadFailure.Reset();
	return true;
}

bool UTerSaveGameSubsystem::IsRuntimeReady() const
{
	return RuntimeOwner.IsValid();
}

bool UTerSaveGameSubsystem::IsRuntimeSaveIsolated() const
{
	// The isolation belongs to the runtime: it lapses with the owner even if EndRuntime never ran.
	return bRuntimeSaveIsolated && RuntimeOwner.IsValid();
}

bool UTerSaveGameSubsystem::GetLastPendingLoadFailure(FTerSaveOperationCompletedMessage& OutFailure) const
{
	if (!LastPendingLoadFailure.IsSet()) return false;
	OutFailure = LastPendingLoadFailure.GetValue();
	return true;
}

void UTerSaveGameSubsystem::ClearLastPendingLoadFailure()
{
	LastPendingLoadFailure.Reset();
}

bool UTerSaveGameSubsystem::RequestAutoSave()
{
	return RequestSave({ ETerSaveReason::Auto, TerSaveGame::AutoSaveSlotName, TerSaveTags::Reason_Save_Auto, TerSaveTags::Reason_Save_Auto });
}

bool UTerSaveGameSubsystem::RequestAutoSaveWithId(const FGuid RequestId)
{
	check(RequestId.IsValid());
	return RequestSave({ ETerSaveReason::Auto, TerSaveGame::AutoSaveSlotName, TerSaveTags::Reason_Save_Auto, TerSaveTags::Reason_Save_Auto, RequestId });
}

bool UTerSaveGameSubsystem::LoadSave(const FString& SlotName)
{
	return RequestRuntimeLoad(SlotName, TerSaveTags::Reason_Load_UserSelection);
}

bool UTerSaveGameSubsystem::LoadSaveForDebug(const FString& SlotName)
{
	return RequestRuntimeLoad(SlotName, TerSaveTags::Reason_Debug);
}

bool UTerSaveGameSubsystem::ShouldShowLoadingScreen(FString& OutReason) const
{
	if (!IsRuntimeLoadPending()) return false;
	OutReason = TEXT("Loading runtime save");
	return true;
}

bool UTerSaveGameSubsystem::RejectLoadBusy(const ETerSaveOperation Operation, const FString& SlotName, const FGameplayTag RequestReason, const FGuid RequestId)
{
	FTerSaveOperationCompletedMessage Message;
	Message.RequestId = RequestId;
	Message.Operation = Operation;
	Message.Result = ETerSaveOperationResult::Rejected;
	Message.SlotName = SlotName;
	Message.SlotIndex = GetManualSlotIndex(SlotName);
	Message.RequestReason = RequestReason;
	Message.FailureReason = ETerSaveFailureReason::LoadInProgress;
	Message.DiagnosticMessage = TEXT("Request rejected because a runtime load is pending or executing.");
	BroadcastSaveOperationCompleted(Message);
	return false;
}

bool UTerSaveGameSubsystem::RequestRuntimeLoad(const FString& SlotName, const FGameplayTag RequestReason)
{
	if (!IsRuntimeReady()) return RejectRuntimeNotReady(ETerSaveOperation::Load, SlotName, RequestReason, FGameplayTag());
	if (IsRuntimeLoadPending()) return RejectLoadBusy(ETerSaveOperation::Load, SlotName, RequestReason);
	if (CanStartRuntimeLoad.IsBound() && !CanStartRuntimeLoad.Execute())
	{
		return RejectLoadBusy(ETerSaveOperation::Load, SlotName, RequestReason);
	}
	// These paths only validate and reject; no file reads or participant work is performed.
	if (!ValidateLoadRequest(SlotName, RequestReason)) return false;
	RuntimeLoadPhase = ERuntimeLoadPhase::WaitingForScreen;
	RuntimeLoadSlot = SlotName;
	RuntimeLoadReason = RequestReason;
	RuntimeLoadOwner = RuntimeOwner;
	RuntimeLoadWorld = GetWorld();
	RuntimeLoadingManager = GetGameInstance()->GetSubsystem<ULoadingScreenManager>();
	if (ULoadingScreenManager* Manager = RuntimeLoadingManager.Get())
	{
		TScriptInterface<ILoadingProcessInterface> Processor;
		Processor.SetObject(this);
		Processor.SetInterface(this);
		Manager->RegisterLoadingProcessor(Processor);
	}
	RuntimeLoadTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickRuntimeLoad));
	OnRuntimeLoadStarted.Broadcast();
	return true;
}

bool UTerSaveGameSubsystem::TickRuntimeLoad(float DeltaTime)
{
	if (!RuntimeLoadOwner.IsValid() || RuntimeOwner != RuntimeLoadOwner || !RuntimeLoadWorld.IsValid() || GetWorld() != RuntimeLoadWorld.Get())
	{
		CancelRuntimeLoad();
		return false;
	}
	if (bRuntimeLoadPresentationFailed)
	{
		RuntimeLoadCompletion = MakeLoadCompletion(RuntimeLoadSlot, RuntimeLoadReason, RuntimeLoadCandidate,
			ETerSaveFailureReason::SectionValidationFailed, TEXT("Player placement failed. Applied save data, if any, was not rolled back."));
		FinishRuntimeLoad();
		return false;
	}
	if (RuntimeLoadPhase == ERuntimeLoadPhase::WaitingForScreen)
	{
		const ULoadingScreenManager* Manager = RuntimeLoadingManager.Get();
		const bool bCanDisplayLoadingScreen = Manager && GetGameInstance()->GetGameViewportClient();
		if (Manager && Manager->GetLoadingScreenDisplayStatus() && !LoadingScreenObservedFrame.IsSet())
		{
			LoadingScreenObservedFrame = GFrameCounter;
		}
		const bool bScreenReady = LoadingScreenObservedFrame.IsSet() && GFrameCounter > LoadingScreenObservedFrame.GetValue();
		if (bCanDisplayLoadingScreen && !bScreenReady) return true;
		RuntimeLoadPhase = ERuntimeLoadPhase::ReadingCandidate;
	}
	if (RuntimeLoadPhase == ERuntimeLoadPhase::ReadingCandidate)
	{
		FString Error;
		ETerSaveFailureReason FailureReason = ETerSaveFailureReason::ReadFailed;
		bool bStarted;
		{
			TGuardValue<bool> ExecutingGuard(bExecutingRuntimeLoad, true);
			bStarted = StartSaveLoadCandidate(RuntimeLoadSlot, RuntimeLoadCandidate.bFromBackup, RuntimeLoadCandidate, Error, FailureReason);
		}
		if (!bStarted)
		{
			return FailRuntimeLoadCandidate(Error, FailureReason);
		}
		RuntimeLoadPhase = ERuntimeLoadPhase::WaitingForAssets;
		// Always yield after starting a batch, including an already-resident or empty batch.
		return true;
	}
	if (RuntimeLoadPhase == ERuntimeLoadPhase::WaitingForAssets)
	{
		if (RuntimeLoadCandidate.Handle.IsValid() && !RuntimeLoadCandidate.Handle->HasLoadCompleted() && !RuntimeLoadCandidate.Handle->WasCanceled()) return true;
		RuntimeLoadPhase = ERuntimeLoadPhase::Applying;
		FString Error;
		bool bPrepared;
		{
			TGuardValue<bool> ExecutingGuard(bExecutingRuntimeLoad, true);
			bPrepared = PrepareSaveLoadCandidate(RuntimeLoadCandidate, Error);
			if (bPrepared)
			{
				ApplyPreparedSaveSections(RuntimeLoadCandidate.Sections);
				BroadcastSaveOperationCompleted(MakeLoadCompletion(RuntimeLoadSlot, RuntimeLoadReason, RuntimeLoadCandidate, ETerSaveFailureReason::None, FString()));
			}
		}
		if (!bPrepared)
		{
			return FailRuntimeLoadCandidate(Error, ETerSaveFailureReason::SectionValidationFailed);
		}
	}
	RuntimeLoadPhase = ERuntimeLoadPhase::WaitingForPresentation;
	if (RuntimeLoadPresentationOwner.IsValid())
	{
		return true;
	}
	FinishRuntimeLoad();
	return false;
}

bool UTerSaveGameSubsystem::HoldRuntimeLoadPresentation(UObject* Owner)
{
	if (!IsValid(Owner) || !IsRuntimeLoadPending() || RuntimeLoadPresentationOwner.IsValid())
	{
		return false;
	}
	RuntimeLoadPresentationOwner = Owner;
	return true;
}

void UTerSaveGameSubsystem::CompleteRuntimeLoadPresentation(UObject* Owner, bool bSuccess)
{
	if (RuntimeLoadPresentationOwner != Owner)
	{
		return;
	}
	RuntimeLoadPresentationOwner.Reset();
	bRuntimeLoadPresentationFailed |= !bSuccess;
	if (!bSuccess && RuntimeLoadCompletion.IsSet())
	{
		RuntimeLoadCompletion->Result = ETerSaveOperationResult::Failed;
		RuntimeLoadCompletion->FailureReason = ETerSaveFailureReason::SectionValidationFailed;
		RuntimeLoadCompletion->DiagnosticMessage = TEXT("Save data applied, but player placement/presentation could not complete. No rollback was performed.");
	}
}

bool UTerSaveGameSubsystem::FailRuntimeLoadCandidate(const FString& Error, const ETerSaveFailureReason FailureReason)
{
	if (!RuntimeLoadCandidate.bFromBackup)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame primary '%s' failed; trying backup. Primary error: %s"), *RuntimeLoadSlot, *Error);
		RuntimeLoadPrimaryError = Error;
		ClearSaveLoadCandidate(RuntimeLoadCandidate);
		RuntimeLoadCandidate.bFromBackup = true;
		RuntimeLoadPhase = ERuntimeLoadPhase::ReadingCandidate;
		return true;
	}
	const FString CombinedError = FString::Printf(TEXT("Primary save failed: %s Backup failed: %s"), *RuntimeLoadPrimaryError, *Error);
	RuntimeLoadCompletion = MakeLoadCompletion(RuntimeLoadSlot, RuntimeLoadReason, RuntimeLoadCandidate, FailureReason, CombinedError);
	FinishRuntimeLoad();
	return false;
}

void UTerSaveGameSubsystem::FinishRuntimeLoad()
{
	FTerSaveOperationCompletedMessage Completion = RuntimeLoadCompletion.IsSet()
		? RuntimeLoadCompletion.GetValue()
		: MakeLoadCompletion(RuntimeLoadSlot, RuntimeLoadReason, RuntimeLoadCandidate, ETerSaveFailureReason::SectionValidationFailed,
			TEXT("Accepted runtime load ended without a non-Rejected completion."));
	if (Completion.Result == ETerSaveOperationResult::Rejected)
	{
		Completion.Result = ETerSaveOperationResult::Failed;
		Completion.FailureReason = ETerSaveFailureReason::SectionValidationFailed;
		Completion.DiagnosticMessage = TEXT("Accepted runtime load ended with only a rejection.");
	}
	const bool bFromQueue = bRuntimeLoadFromQueue;
	const FString SlotName = RuntimeLoadSlot;
	ClearRuntimeLoad();
	if (bFromQueue && Completion.Result != ETerSaveOperationResult::Success)
	{
		LastPendingLoadFailure = Completion;
		RuntimeOwner.Reset();
	}
	BroadcastSaveOperationCompleted(Completion);
	if (bFromQueue && Completion.Result != ETerSaveOperationResult::Success)
	{
		OnPendingLoadFailed.Broadcast(SlotName);
	}
}

void UTerSaveGameSubsystem::ClearRuntimeLoad()
{
	ClearSaveLoadCandidate(RuntimeLoadCandidate);
	RuntimeLoadPrimaryError.Reset();
	FTSTicker::GetCoreTicker().RemoveTicker(RuntimeLoadTicker);
	RuntimeLoadTicker.Reset();
	if (ULoadingScreenManager* Manager = RuntimeLoadingManager.Get())
	{
		TScriptInterface<ILoadingProcessInterface> Processor;
		Processor.SetObject(this);
		Processor.SetInterface(this);
		Manager->UnregisterLoadingProcessor(Processor);
	}
	RuntimeLoadingManager.Reset();
	RuntimeLoadPhase = ERuntimeLoadPhase::Idle;
	RuntimeLoadSlot.Reset();
	RuntimeLoadOwner.Reset();
	RuntimeLoadWorld.Reset();
	LoadingScreenObservedFrame.Reset();
	RuntimeLoadCompletion.Reset();
	RuntimeLoadPresentationOwner.Reset();
	bRuntimeLoadFromQueue = false;
	bRuntimeLoadPresentationFailed = false;
}

void UTerSaveGameSubsystem::CancelRuntimeLoad()
{
	if (!IsRuntimeLoadPending() || bExecutingRuntimeLoad) return;
	const FString SlotName = RuntimeLoadSlot;
	const FGameplayTag Reason = RuntimeLoadReason;
	ClearRuntimeLoad();
	FTerSaveOperationCompletedMessage Message;
	Message.Operation = ETerSaveOperation::Load;
	Message.Result = ETerSaveOperationResult::Failed;
	Message.SlotName = SlotName;
	Message.SlotIndex = GetManualSlotIndex(SlotName);
	Message.RequestReason = Reason;
	Message.FailureReason = ETerSaveFailureReason::RuntimeNotReady;
	Message.DiagnosticMessage = TEXT("Accepted runtime load cancelled because its runtime or world ended.");
	BroadcastSaveOperationCompleted(Message);
}

void UTerSaveGameSubsystem::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (RuntimeLoadWorld.Get() == World)
	{
		RuntimeOwner.Reset();
		bRuntimeSaveIsolated = false;
		CancelRuntimeLoad();
	}
}

bool UTerSaveGameSubsystem::ValidateLoadRequest(const FString& SlotName, const FGameplayTag RequestReason)
{
	if (bSaveInProgress)
	{
		const FString Message = TEXT("Load rejected because an asynchronous save is in progress.");
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame: %s"), *Message);
		FTerSaveOperationCompletedMessage CompletionMessage;
		CompletionMessage.Operation = ETerSaveOperation::Load;
		CompletionMessage.Result = ETerSaveOperationResult::Rejected;
		CompletionMessage.SlotName = SlotName;
		CompletionMessage.SlotIndex = GetManualSlotIndex(SlotName);
		CompletionMessage.RequestReason = RequestReason;
		CompletionMessage.FailureReason = ETerSaveFailureReason::SaveInProgress;
		CompletionMessage.DiagnosticMessage = Message;
		BroadcastSaveOperationCompleted(CompletionMessage);
		return false;
	}
	if (!IsValidSlotName(SlotName))
	{
		const FString Message = FString::Printf(TEXT("Slot name '%s' is invalid. Use only letters, numbers, '_' and '-'."), *SlotName);
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame: %s"), *Message);
		FTerSaveOperationCompletedMessage CompletionMessage;
		CompletionMessage.Operation = ETerSaveOperation::Load;
		CompletionMessage.Result = ETerSaveOperationResult::Rejected;
		CompletionMessage.SlotName = SlotName;
		CompletionMessage.SlotIndex = GetManualSlotIndex(SlotName);
		CompletionMessage.RequestReason = RequestReason;
		CompletionMessage.FailureReason = ETerSaveFailureReason::InvalidSlot;
		CompletionMessage.DiagnosticMessage = Message;
		BroadcastSaveOperationCompleted(CompletionMessage);
		return false;
	}

	return true;
}

bool UTerSaveGameSubsystem::StartSaveLoadCandidate(const FString& SlotName, const bool bFromBackup,
	FSaveLoadCandidate& Candidate, FString& OutError, ETerSaveFailureReason& OutFailureReason) const
{
	Candidate.bFromBackup = bFromBackup;
	FString Json;
	OutFailureReason = ETerSaveFailureReason::ReadFailed;
	if (!(bFromBackup ? ReadJsonFile(GetBackupPath(SlotName), Json, OutError) : ReadSaveJson(SlotName, Json, OutError))) return false;
	OutFailureReason = ETerSaveFailureReason::ParseFailed;
	if (!ParseSaveJson(Json, Candidate.Metadata, Candidate.Sections, OutError)) return false;

	OutFailureReason = ETerSaveFailureReason::SectionValidationFailed;
	TArray<FTerSaveSectionDataView> SectionViews;
	for (const FPreparedSaveSection& Section : Candidate.Sections)
	{
		SectionViews.Add({ Section.RegisteredSection.Category, Section.RegisteredSection.Section, &Section.DataJson, Section.bResetToDefault });
	}
	const FTerSaveAssetCollectionContext Context { SectionViews };
	for (const FPreparedSaveSection& Section : Candidate.Sections)
	{
		const ITerSaveSectionParticipant* Participant = Cast<ITerSaveSectionParticipant>(Section.RegisteredSection.Participant.Get());
		if (!Participant)
		{
			OutError = TEXT("A save participant became unavailable before asset collection.");
			return false;
		}
		FString CollectionError;
		if (!Participant->CollectSaveAssets(Section.DataJson, Section.bResetToDefault, Context, Candidate.Assets, CollectionError))
		{
			OutError = FString::Printf(TEXT("Categories.%s.%s asset collection failed: %s"),
				*Section.RegisteredSection.Category.ToString(), *Section.RegisteredSection.Section.ToString(), *CollectionError);
			return false;
		}
	}
	TArray<FSoftObjectPath> Paths = Candidate.Assets.RequiredPaths;
	for (const FSoftObjectPath& Path : Candidate.Assets.OptionalPaths) Paths.AddUnique(Path);
	if (!Paths.IsEmpty())
	{
		Candidate.Handle = UTerAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);
		if (!Candidate.Handle.IsValid())
		{
			OutError = TEXT("The save asset batch could not be requested.");
			return false;
		}
	}
	return true;
}

bool UTerSaveGameSubsystem::PrepareSaveLoadCandidate(const FSaveLoadCandidate& Candidate, FString& OutError) const
{
	if (Candidate.Handle.IsValid() && (Candidate.Handle->WasCanceled() || !Candidate.Handle->HasLoadCompleted()))
	{
		OutError = TEXT("The save asset batch was cancelled or did not complete.");
		return false;
	}
	for (const FSoftObjectPath& Path : Candidate.Assets.RequiredPaths)
	{
		if (!Path.ResolveObject())
		{
			OutError = FString::Printf(TEXT("Required save asset '%s' failed to load."), *Path.ToString());
			return false;
		}
	}
	// Weak participants may disappear while the batch is loading. Never enter the checked prepare/apply loops then.
	for (const FPreparedSaveSection& Section : Candidate.Sections)
	{
		if (!Cast<ITerSaveSectionParticipant>(Section.RegisteredSection.Participant.Get()))
		{
			OutError = TEXT("A save participant became unavailable while assets were loading.");
			return false;
		}
	}
	return PrepareAndValidateSaveSections(Candidate.Sections, OutError);
}

void UTerSaveGameSubsystem::ClearSaveLoadCandidate(FSaveLoadCandidate& Candidate) const
{
	DiscardPreparedSaveSections(Candidate.Sections);
	if (Candidate.Handle.IsValid())
	{
		if (!Candidate.Handle->HasLoadCompleted()) Candidate.Handle->CancelHandle();
		else Candidate.Handle->ReleaseHandle();
	}
	Candidate = FSaveLoadCandidate();
}

FTerSaveOperationCompletedMessage UTerSaveGameSubsystem::MakeLoadCompletion(const FString& SlotName, const FGameplayTag RequestReason,
	const FSaveLoadCandidate& Candidate, const ETerSaveFailureReason FailureReason, const FString& Error) const
{
	const bool bSucceeded = FailureReason == ETerSaveFailureReason::None;
	FTerSaveOperationCompletedMessage Completion;
	Completion.Operation = ETerSaveOperation::Load;
	Completion.Result = bSucceeded ? ETerSaveOperationResult::Success : ETerSaveOperationResult::Failed;
	Completion.SlotName = SlotName;
	Completion.SlotIndex = GetManualSlotIndex(SlotName);
	Completion.RequestReason = RequestReason;
	Completion.FailureReason = FailureReason;
	if (bSucceeded)
	{
		Completion.SaveDataReason = Candidate.Metadata.SaveDataReason;
		Completion.SavedAtUtc = Candidate.Metadata.SavedAtUtc;
		Completion.bHasSavedAtUtc = true;
		Completion.bLoadedFromBackup = Candidate.bFromBackup;
		Completion.DiagnosticMessage = FString::Printf(TEXT("Loaded '%s'%s."), *SlotName, Candidate.bFromBackup ? TEXT(" from backup") : TEXT(""));
		UE_LOG(LogTer, Log, TEXT("Ter.SaveGame: %s"), *Completion.DiagnosticMessage);
	}
	else
	{
		Completion.DiagnosticMessage = Error;
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame load failed for '%s': %s"), *SlotName, *Error);
	}
	return Completion;
}

bool UTerSaveGameSubsystem::LoadSaveSlot(const int32 SlotIndex)
{
	const FString SlotName = GetManualSlotName(SlotIndex);
	if (!SlotName.IsEmpty())
	{
		return LoadSave(SlotName);
	}

	FTerSaveOperationCompletedMessage CompletionMessage;
	CompletionMessage.Operation = ETerSaveOperation::Load;
	CompletionMessage.Result = ETerSaveOperationResult::Rejected;
	CompletionMessage.SlotIndex = SlotIndex;
	CompletionMessage.RequestReason = TerSaveTags::Reason_Load_UserSelection;
	CompletionMessage.FailureReason = ETerSaveFailureReason::InvalidSlot;
	CompletionMessage.DiagnosticMessage = FString::Printf(TEXT("Manual load slot index %d is outside the supported range."), SlotIndex);
	UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame: %s"), *CompletionMessage.DiagnosticMessage);
	BroadcastSaveOperationCompleted(CompletionMessage);
	return false;
}

bool UTerSaveGameSubsystem::LoadMostRecentSave()
{
	FString NewestSlot;
	FDateTime NewestTimestamp = FDateTime::MinValue();
	const auto ConsiderSlot = [this, &NewestSlot, &NewestTimestamp](const FString& SlotName)
	{
		const FDateTime PrimaryTimestamp = IFileManager::Get().GetTimeStamp(*GetSavePath(SlotName));
		const FDateTime BackupTimestamp = IFileManager::Get().GetTimeStamp(*GetBackupPath(SlotName));
		const FDateTime SlotTimestamp = PrimaryTimestamp > BackupTimestamp ? PrimaryTimestamp : BackupTimestamp;
		if (SlotTimestamp > NewestTimestamp)
		{
			NewestTimestamp = SlotTimestamp;
			NewestSlot = SlotName;
		}
	};

	ConsiderSlot(TerSaveGame::AutoSaveSlotName);
	for (int32 SlotIndex = 1; SlotIndex <= TerSaveGame::MaxManualSlots; ++SlotIndex)
	{
		ConsiderSlot(GetManualSlotName(SlotIndex));
	}

	return !NewestSlot.IsEmpty() && LoadSave(NewestSlot);
}

bool UTerSaveGameSubsystem::GetManualSlotTimestamp(const int32 SlotIndex, FDateTime& OutSavedAtUtc) const
{
	OutSavedAtUtc = FDateTime::MinValue();
	if (SlotIndex < 1 || SlotIndex > TerSaveGame::MaxManualSlots)
	{
		return false;
	}
	const FString SlotName = GetManualSlotName(SlotIndex);
	const FDateTime PrimaryTimestamp = IFileManager::Get().GetTimeStamp(*GetSavePath(SlotName));
	const FDateTime BackupTimestamp = IFileManager::Get().GetTimeStamp(*GetBackupPath(SlotName));
	OutSavedAtUtc = PrimaryTimestamp > BackupTimestamp ? PrimaryTimestamp : BackupTimestamp;
	return OutSavedAtUtc > FDateTime::MinValue();
}

bool UTerSaveGameSubsystem::DumpSave(const FString& SlotName) const
{
	FString Json;
	FString Error;
	if (!ReadSaveJson(SlotName, Json, Error))
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame dump failed: %s"), *Error);
		return false;
	}

	UE_LOG(LogTer, Log, TEXT("Ter.SaveGame dump '%s':\n%s"), *SlotName, *Json);
	return true;
}

bool UTerSaveGameSubsystem::IsSaveInProgress() const
{
	return bSaveInProgress;
}

bool UTerSaveGameSubsystem::RequestSave(FPendingSaveRequest Request)
{
	if (bDeinitialized)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame cannot accept a save after Deinitialize."));
		return false;
	}

	if (!Request.RequestId.IsValid())
	{
		Request.RequestId = FGuid::NewGuid();
	}
	if (IsRuntimeSaveIsolated())
	{
		return RejectSavingDisabled(Request);
	}
	if (IsRuntimeLoadPending())
	{
		return RejectLoadBusy(ETerSaveOperation::Save, Request.SlotName, Request.RequestReason, Request.RequestId);
	}
#if UE_BUILD_SHIPPING
	if (!IsRuntimeReady())
	{
		return RejectRuntimeNotReady(ETerSaveOperation::Save, Request.SlotName, Request.RequestReason, Request.SaveDataReason, Request.RequestId);
	}
#else
	if (!IsRuntimeReady())
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame debug save bypass: RequestSave is proceeding without runtime/section readiness."));
	}
#endif
	if (bSaveInProgress)
	{
		const TOptional<FPendingSaveRequest> SupersededRequest = PendingSaveRequest;
		PendingSaveRequest = Request;
		UE_LOG(LogTer, Log, TEXT("Ter.SaveGame queued a %s save request."), Request.Reason == ETerSaveReason::Manual ? TEXT("manual") : TEXT("automatic"));
		if (SupersededRequest.IsSet())
		{
			FTerSaveOperationCompletedMessage Completion;
			Completion.RequestId = SupersededRequest->RequestId;
			Completion.Result = ETerSaveOperationResult::Rejected;
			Completion.SlotName = SupersededRequest->SlotName;
			Completion.SlotIndex = GetManualSlotIndex(Completion.SlotName);
			Completion.RequestReason = SupersededRequest->RequestReason;
			Completion.SaveDataReason = SupersededRequest->SaveDataReason;
			Completion.FailureReason = ETerSaveFailureReason::RequestSuperseded;
			Completion.DiagnosticMessage = TEXT("Queued save was replaced by a newer request.");
			BroadcastSaveOperationCompleted(Completion);
		}
		return true;
	}

	return StartSave(Request);
}

bool UTerSaveGameSubsystem::StartSave(const FPendingSaveRequest& Request)
{
	if (bDeinitialized)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame cannot start a save after Deinitialize."));
		return false;
	}

	if (IsRuntimeSaveIsolated())
	{
		return RejectSavingDisabled(Request);
	}
	if (IsRuntimeLoadPending())
	{
		return RejectLoadBusy(ETerSaveOperation::Save, Request.SlotName, Request.RequestReason, Request.RequestId);
	}
#if UE_BUILD_SHIPPING
	if (!IsRuntimeReady())
	{
		return RejectRuntimeNotReady(ETerSaveOperation::Save, Request.SlotName, Request.RequestReason, Request.SaveDataReason, Request.RequestId);
	}
#else
	if (!IsRuntimeReady())
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame debug save bypass: StartSave is proceeding without runtime/section readiness."));
	}
#endif
	FString SlotName = Request.SlotName;
	if (Request.Reason == ETerSaveReason::Manual && SlotName.IsEmpty() && !TryAllocateManualSlotName(SlotName))
	{
		const FString Message = TEXT("All managed manual save slots are occupied.");
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame save rejected: %s"), *Message);
		FTerSaveOperationCompletedMessage CompletionMessage;
		CompletionMessage.Operation = ETerSaveOperation::Save;
		CompletionMessage.Result = ETerSaveOperationResult::Rejected;
		CompletionMessage.RequestReason = Request.RequestReason;
		CompletionMessage.SaveDataReason = Request.SaveDataReason;
		CompletionMessage.FailureReason = ETerSaveFailureReason::NoFreeManualSlot;
		CompletionMessage.RequestId = Request.RequestId;
		CompletionMessage.DiagnosticMessage = Message;
		BroadcastSaveOperationCompleted(CompletionMessage);
		return false;
	}
	if (SlotName.IsEmpty())
	{
		SlotName = TerSaveGame::AutoSaveSlotName;
	}

	FString Json;
	FString BuildError;
	FDateTime SavedAtUtc;
	bool bBackUpMainFile = false;
	if (!BuildSaveJson(Request, SlotName, SavedAtUtc, Json, bBackUpMainFile, BuildError))
	{
		const FString Message = FString::Printf(TEXT("Could not build save '%s': %s"), *SlotName, *BuildError);
		UE_LOG(LogTer, Error, TEXT("Ter.SaveGame save failed: %s"), *Message);
		FTerSaveOperationCompletedMessage CompletionMessage;
		CompletionMessage.Operation = ETerSaveOperation::Save;
		CompletionMessage.Result = ETerSaveOperationResult::Failed;
		CompletionMessage.SlotName = SlotName;
		CompletionMessage.SlotIndex = GetManualSlotIndex(SlotName);
		CompletionMessage.RequestReason = Request.RequestReason;
		CompletionMessage.SaveDataReason = Request.SaveDataReason;
		CompletionMessage.FailureReason = ETerSaveFailureReason::BuildFailed;
		CompletionMessage.RequestId = Request.RequestId;
		CompletionMessage.DiagnosticMessage = Message;
		BroadcastSaveOperationCompleted(CompletionMessage);
		return false;
	}

	const FString MainPath = GetSavePath(SlotName);
	const FString BackupPath = GetBackupPath(SlotName);
	const FString TemporaryPath = GetTemporaryPath(SlotName);

	if (!IFileManager::Get().MakeDirectory(*GetSaveDirectory(), true))
	{
		const FString Message = FString::Printf(TEXT("Could not create save directory '%s'."), *GetSaveDirectory());
		UE_LOG(LogTer, Error, TEXT("Ter.SaveGame save failed: %s"), *Message);
		FTerSaveOperationCompletedMessage CompletionMessage;
		CompletionMessage.Operation = ETerSaveOperation::Save;
		CompletionMessage.Result = ETerSaveOperationResult::Failed;
		CompletionMessage.SlotName = SlotName;
		CompletionMessage.SlotIndex = GetManualSlotIndex(SlotName);
		CompletionMessage.RequestReason = Request.RequestReason;
		CompletionMessage.SaveDataReason = Request.SaveDataReason;
		CompletionMessage.FailureReason = ETerSaveFailureReason::SaveDirectoryUnavailable;
		CompletionMessage.RequestId = Request.RequestId;
		CompletionMessage.DiagnosticMessage = Message;
		BroadcastSaveOperationCompleted(CompletionMessage);
		return false;
	}

	bSaveInProgress = true;
	TWeakObjectPtr<UTerSaveGameSubsystem> WeakThis(this);
	Async(EAsyncExecution::ThreadPool, [WeakThis, Request, Json, MainPath, BackupPath, TemporaryPath, SlotName, SavedAtUtc, bBackUpMainFile]()
	{
		bool bSuccess = FFileHelper::SaveStringToFile(Json, *TemporaryPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		ETerSaveFailureReason FailureReason = ETerSaveFailureReason::None;
		FString Message;
		IFileManager& FileManager = IFileManager::Get();

		if (!bSuccess)
		{
			FailureReason = ETerSaveFailureReason::TemporaryWriteFailed;
			Message = FString::Printf(TEXT("Could not write temporary save '%s'."), *TemporaryPath);
		}
		else if (bBackUpMainFile && FileManager.Copy(*BackupPath, *MainPath, true, true) != COPY_OK)
		{
			FileManager.Delete(*TemporaryPath, false, true, true);
			bSuccess = false;
			FailureReason = ETerSaveFailureReason::BackupFailed;
			Message = FString::Printf(TEXT("Could not back up save '%s'."), *MainPath);
		}
		else if (!FileManager.Move(*MainPath, *TemporaryPath, true, true, true, false))
		{
			if (FileManager.FileExists(*MainPath))
			{
				FileManager.Delete(*TemporaryPath, false, true, true);
			}
			bSuccess = false;
			FailureReason = ETerSaveFailureReason::ReplaceFailed;
			Message = FString::Printf(TEXT("Could not replace save '%s'; temporary data is retained if the main file is absent."), *MainPath);
		}
		else
		{
			Message = FString::Printf(TEXT("Saved '%s'."), *SlotName);
		}

		AsyncTask(ENamedThreads::GameThread, [WeakThis, Request, SlotName, SavedAtUtc, bSuccess, FailureReason, Message]()
		{
			if (UTerSaveGameSubsystem* SaveSubsystem = WeakThis.Get())
			{
				SaveSubsystem->HandleSaveCompleted(Request, SlotName, SavedAtUtc, bSuccess, FailureReason, Message);
			}
		});
	});
	return true;
}

void UTerSaveGameSubsystem::HandleSaveCompleted(const FPendingSaveRequest& Request, const FString& SlotName, const FDateTime& SavedAtUtc, const bool bSuccess, const ETerSaveFailureReason FailureReason, const FString& Message)
{
	if (bSuccess)
	{
		UE_LOG(LogTer, Log, TEXT("Ter.SaveGame: %s"), *Message);
	}
	else
	{
		UE_LOG(LogTer, Error, TEXT("Ter.SaveGame: %s"), *Message);
	}
	FTerSaveOperationCompletedMessage CompletionMessage;
	CompletionMessage.Operation = ETerSaveOperation::Save;
	CompletionMessage.Result = bSuccess ? ETerSaveOperationResult::Success : ETerSaveOperationResult::Failed;
	CompletionMessage.RequestId = Request.RequestId;
	CompletionMessage.SlotName = SlotName;
	CompletionMessage.SlotIndex = GetManualSlotIndex(SlotName);
	CompletionMessage.RequestReason = Request.RequestReason;
	CompletionMessage.SaveDataReason = Request.SaveDataReason;
	CompletionMessage.SavedAtUtc = SavedAtUtc;
	CompletionMessage.bHasSavedAtUtc = bSuccess;
	CompletionMessage.FailureReason = FailureReason;
	CompletionMessage.DiagnosticMessage = Message;
	BroadcastSaveOperationCompleted(CompletionMessage);

	bSaveInProgress = false;
	if (!bDeinitialized && PendingSaveRequest.IsSet())
	{
		const FPendingSaveRequest NextRequest = PendingSaveRequest.GetValue();
		PendingSaveRequest.Reset();
		StartSave(NextRequest);
	}
}

void UTerSaveGameSubsystem::BroadcastSaveOperationCompleted(const FTerSaveOperationCompletedMessage& Message)
{
	if (bExecutingRuntimeLoad && Message.Operation == ETerSaveOperation::Load && Message.Result != ETerSaveOperationResult::Rejected)
	{
		RuntimeLoadCompletion = Message;
		return;
	}
	if (bCapturingPendingLoadFailure && Message.Operation == ETerSaveOperation::Load && Message.Result != ETerSaveOperationResult::Success)
	{
		LastPendingLoadFailure = Message;
	}
	UGameInstance* GameInstance = GetGameInstance();
	UGameplayMessageSubsystem* MessageSubsystem = GameInstance
		? GameInstance->GetSubsystem<UGameplayMessageSubsystem>()
		: nullptr;
	if (!MessageSubsystem)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame cannot broadcast completion: GameplayMessageSubsystem is unavailable."));
		return;
	}

	const FGameplayTag Channel = Message.Operation == ETerSaveOperation::Save
		? TerSaveTags::Message_SaveCompleted
		: TerSaveTags::Message_LoadCompleted;
	MessageSubsystem->BroadcastMessage(Channel, Message);
}

namespace TerSaveGameSubsystemPrivate
{
	// Inspect only the file envelope. Carry-forward must not migrate or prepare participant data.
	bool ReadStoredCategories(const FString& Path, const TSet<FString>& RegisteredSectionKeys,
		TSharedPtr<FJsonObject>& OutCategories, FString& OutError)
	{
		FString Json;
		if (!FFileHelper::LoadFileToString(Json, *Path))
		{
			OutError = TEXT("The file could not be read.");
			return false;
		}

		TSharedPtr<FJsonObject> RootObject;
		const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Json);
		if (!FJsonSerializer::Deserialize(Reader, RootObject) || !RootObject.IsValid())
		{
			OutError = TEXT("The root JSON object could not be parsed.");
			return false;
		}

		const TSharedPtr<FJsonObject>* HeaderObject = nullptr;
		double FormatVersion = 0.0;
		FString SavedAtUtc;
		FDateTime SavedAt;
		if (!RootObject->TryGetObjectField(TEXT("Header"), HeaderObject)
			|| !HeaderObject || !HeaderObject->IsValid()
			|| !(*HeaderObject)->TryGetNumberField(TEXT("FormatVersion"), FormatVersion)
			|| FormatVersion != TerSaveGame::FormatVersion
			|| !(*HeaderObject)->TryGetStringField(TEXT("SavedAtUtc"), SavedAtUtc)
			|| !FDateTime::ParseIso8601(*SavedAtUtc, SavedAt))
		{
			OutError = TEXT("Header, FormatVersion or SavedAtUtc is missing or invalid.");
			return false;
		}

		FString SaveDataReason;
		if ((*HeaderObject)->TryGetStringField(TEXT("SaveDataReason"), SaveDataReason))
		{
			if (!FGameplayTag::RequestGameplayTag(FName(*SaveDataReason), false).IsValid())
			{
				OutError = TEXT("Header.SaveDataReason must be a valid GameplayTag.");
				return false;
			}
		}
		else
		{
			FString Reason;
			if (!(*HeaderObject)->TryGetStringField(TEXT("Reason"), Reason)
				|| (Reason != TEXT("Manual") && Reason != TEXT("Auto")))
			{
				OutError = TEXT("Header.Reason must be Manual or Auto when SaveDataReason is absent.");
				return false;
			}
		}

		const TSharedPtr<FJsonObject>* CategoriesObject = nullptr;
		if (!RootObject->TryGetObjectField(TEXT("Categories"), CategoriesObject)
			|| !CategoriesObject || !CategoriesObject->IsValid() || (*CategoriesObject)->Values.IsEmpty())
		{
			OutError = TEXT("Categories is missing, invalid or empty.");
			return false;
		}

		for (const TPair<FString, TSharedPtr<FJsonValue>>& CategoryPair : (*CategoriesObject)->Values)
		{
			const TSharedPtr<FJsonObject> CategoryObject = CategoryPair.Value.IsValid()
				? CategoryPair.Value->AsObject()
				: nullptr;
			if (!CategoryObject.IsValid())
			{
				OutError = FString::Printf(TEXT("Categories.%s must be a JSON object."), *CategoryPair.Key);
				return false;
			}

			for (const TPair<FString, TSharedPtr<FJsonValue>>& SectionPair : CategoryObject->Values)
			{
				const TSharedPtr<FJsonObject> SectionObject = SectionPair.Value.IsValid()
					? SectionPair.Value->AsObject()
					: nullptr;
				if (SectionObject.IsValid()
					&& !RegisteredSectionKeys.Contains(
						FName(*CategoryPair.Key).ToString() + TEXT(".") + FName(*SectionPair.Key).ToString()))
				{
					continue;
				}
				double Version = 0.0;
				const TSharedPtr<FJsonObject>* DataObject = nullptr;
				if (!SectionObject.IsValid()
					|| !SectionObject->TryGetNumberField(TEXT("Version"), Version)
					|| Version < 1.0 || Version > static_cast<double>(MAX_int32) || FMath::Frac(Version) != 0.0
					|| !SectionObject->TryGetObjectField(TEXT("Data"), DataObject)
					|| !DataObject || !DataObject->IsValid())
				{
					OutError = FString::Printf(TEXT("Categories.%s.%s requires an object with a positive int32 Version and object Data."),
						*CategoryPair.Key, *SectionPair.Key);
					return false;
				}
			}
		}

		OutCategories = *CategoriesObject;
		return true;
	}
}

const FString& UTerSaveGameSubsystem::GetAutoSaveSlotName()
{
	static const FString SlotName(TerSaveGame::AutoSaveSlotName);
	return SlotName;
}

bool UTerSaveGameSubsystem::HasAutoSave() const
{
	const FString& SlotName = GetAutoSaveSlotName();
	return IFileManager::Get().FileExists(*GetSavePath(SlotName))
		|| IFileManager::Get().FileExists(*GetBackupPath(SlotName));
}

bool UTerSaveGameSubsystem::ReadSlotSection(const FString& SlotName, const FName Category,
	const FName Section, FString& OutJson, int32& OutVersion) const
{
	OutJson.Reset();
	OutVersion = 0;
	if (!IsValidSlotName(SlotName))
	{
		return false;
	}

	const FString CandidatePaths[] =
	{
		GetSavePath(SlotName), GetBackupPath(SlotName)
	};
	const TSet<FString> NoRegisteredSections;
	for (const FString& Path : CandidatePaths)
	{
		TSharedPtr<FJsonObject> Categories;
		FString Error;
		if (!TerSaveGameSubsystemPrivate::ReadStoredCategories(Path, NoRegisteredSections, Categories, Error))
		{
			continue;
		}

		const TSharedPtr<FJsonObject>* CategoryObject = nullptr;
		const TSharedPtr<FJsonObject>* SectionObject = nullptr;
		const TSharedPtr<FJsonObject>* DataObject = nullptr;
		double Version = 0.0;
		if (!Categories->TryGetObjectField(Category.ToString(), CategoryObject)
			|| !CategoryObject || !CategoryObject->IsValid()
			|| !(*CategoryObject)->TryGetObjectField(Section.ToString(), SectionObject)
			|| !SectionObject || !SectionObject->IsValid()
			|| !(*SectionObject)->TryGetNumberField(TEXT("Version"), Version)
			|| Version < 1.0 || Version > static_cast<double>(MAX_int32) || FMath::Frac(Version) != 0.0
			|| !(*SectionObject)->TryGetObjectField(TEXT("Data"), DataObject)
			|| !DataObject || !DataObject->IsValid())
		{
			continue;
		}

		FString DataJson;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&DataJson);
		if (FJsonSerializer::Serialize((*DataObject).ToSharedRef(), Writer))
		{
			OutJson = MoveTemp(DataJson);
			OutVersion = static_cast<int32>(Version);
			return true;
		}
	}
	return false;
}

bool UTerSaveGameSubsystem::BuildSaveJson(const FPendingSaveRequest& Request, const FString& SlotName,
	FDateTime& OutSavedAtUtc, FString& OutJson, bool& bOutBackUpMainFile, FString& OutError) const
{
	TArray<FRegisteredSaveSection> RegisteredSections;
	GetSortedRegisteredSaveSections(RegisteredSections);
	TSet<FString> RegisteredSectionKeys;
	for (const FRegisteredSaveSection& RegisteredSection : RegisteredSections)
	{
		RegisteredSectionKeys.Add(MakeSaveSectionKey(RegisteredSection.Category, RegisteredSection.Section));
	}

	bOutBackUpMainFile = false;
	TSharedPtr<FJsonObject> StoredCategories;
	bool bFoundExistingFile = false;
	const FString CandidatePaths[] = { GetSavePath(SlotName), GetBackupPath(SlotName) };
	for (int32 CandidateIndex = 0; CandidateIndex < UE_ARRAY_COUNT(CandidatePaths); ++CandidateIndex)
	{
		const FString& Path = CandidatePaths[CandidateIndex];
		if (!IFileManager::Get().FileExists(*Path))
		{
			continue;
		}

		bFoundExistingFile = true;
		FString ReadError;
		if (TerSaveGameSubsystemPrivate::ReadStoredCategories(Path, RegisteredSectionKeys, StoredCategories, ReadError))
		{
			bOutBackUpMainFile = CandidateIndex == 0;
			break;
		}

		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame carry-forward candidate '%s' failed: %s"), *Path, *ReadError);
	}

	if (bFoundExistingFile && !StoredCategories.IsValid())
	{
		OutError = TEXT("No valid existing main or backup file is available for carry-forward; refusing to overwrite the slot.");
		return false;
	}

	TSharedRef<FJsonObject> RootObject = MakeShared<FJsonObject>();

	TSharedRef<FJsonObject> HeaderObject = MakeShared<FJsonObject>();
	HeaderObject->SetNumberField(TEXT("FormatVersion"), TerSaveGame::FormatVersion);
	const FString SavedAtUtcText = FDateTime::UtcNow().ToIso8601();
	if (!FDateTime::ParseIso8601(*SavedAtUtcText, OutSavedAtUtc))
	{
		OutError = TEXT("Could not normalize the save timestamp.");
		return false;
	}
	HeaderObject->SetStringField(TEXT("SavedAtUtc"), SavedAtUtcText);
	HeaderObject->SetStringField(TEXT("Reason"), Request.Reason == ETerSaveReason::Manual ? TEXT("Manual") : TEXT("Auto"));
	HeaderObject->SetStringField(TEXT("SaveDataReason"), Request.SaveDataReason.ToString());
	RootObject->SetObjectField(TEXT("Header"), HeaderObject);

	TSharedRef<FJsonObject> CategoriesObject = MakeShared<FJsonObject>();

	TMap<FString, TSharedRef<FJsonObject>> CategoryObjects;

	if (StoredCategories.IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& CategoryPair : StoredCategories->Values)
		{
			TSharedRef<FJsonObject>& CategoryObject = CategoryObjects.FindOrAdd(CategoryPair.Key, MakeShared<FJsonObject>());
			for (const TPair<FString, TSharedPtr<FJsonValue>>& SectionPair : CategoryPair.Value->AsObject()->Values)
			{
				const FString Key = MakeSaveSectionKey(FName(*CategoryPair.Key), FName(*SectionPair.Key));
				if (RegisteredSectionKeys.Contains(Key))
				{
					continue;
				}

				CategoryObject->SetField(SectionPair.Key, SectionPair.Value);
				UE_LOG(LogTer, Verbose, TEXT("Ter.SaveGame carried forward Categories.%s.%s unchanged."),
					*CategoryPair.Key, *SectionPair.Key);
			}
		}
	}

	for (const FRegisteredSaveSection& RegisteredSection : RegisteredSections)
	{
		ITerSaveSectionParticipant* SaveSectionParticipant = Cast<ITerSaveSectionParticipant>(RegisteredSection.Participant.Get());
		check(SaveSectionParticipant);

		FString DataJson;
		FString CaptureError;
		if (!SaveSectionParticipant->CaptureSaveData(DataJson, CaptureError))
		{
			OutError = FString::Printf(TEXT("Categories.%s.%s capture failed: %s"), *RegisteredSection.Category.ToString(), *RegisteredSection.Section.ToString(), *CaptureError);
			return false;
		}

		TSharedPtr<FJsonObject> DataObject;
		const TSharedRef<TJsonReader<TCHAR>> DataReader = TJsonReaderFactory<TCHAR>::Create(DataJson);
		if (!FJsonSerializer::Deserialize(DataReader, DataObject) || !DataObject.IsValid())
		{
			OutError = FString::Printf(TEXT("Categories.%s.%s capture did not produce a JSON object."), *RegisteredSection.Category.ToString(), *RegisteredSection.Section.ToString());
			return false;
		}

		TSharedRef<FJsonObject>& CategoryObject = CategoryObjects.FindOrAdd(RegisteredSection.Category.ToString(), MakeShared<FJsonObject>());
		TSharedRef<FJsonObject> SectionObject = MakeShared<FJsonObject>();
		SectionObject->SetNumberField(TEXT("Version"), SaveSectionParticipant->GetSaveSectionVersion());
		SectionObject->SetObjectField(TEXT("Data"), DataObject.ToSharedRef());
		CategoryObject->SetObjectField(RegisteredSection.Section.ToString(), SectionObject);
	}

	bool bHasSavedSection = false;
	for (const TPair<FString, TSharedRef<FJsonObject>>& CategoryPair : CategoryObjects)
	{
		bHasSavedSection |= !CategoryPair.Value->Values.IsEmpty();
		CategoriesObject->SetObjectField(CategoryPair.Key, CategoryPair.Value);
	}
	if (!bHasSavedSection)
	{
		OutError = TEXT("Categories must contain at least one saved section.");
		return false;
	}
	RootObject->SetObjectField(TEXT("Categories"), CategoriesObject);

	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&OutJson);
	if (!FJsonSerializer::Serialize(RootObject, Writer))
	{
		OutError = TEXT("Could not serialize the save root JSON object.");
		return false;
	}

	return true;
}

bool UTerSaveGameSubsystem::ParseSaveJson(const FString& Json, FSaveFileMetadata& OutMetadata, TArray<FPreparedSaveSection>& OutPreparedSections, FString& OutError) const
{
	OutPreparedSections.Reset();
	OutMetadata = FSaveFileMetadata();

	TSharedPtr<FJsonObject> RootObject;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, RootObject) || !RootObject.IsValid())
	{
		OutError = TEXT("The root JSON object could not be parsed.");
		return false;
	}

	const TSharedPtr<FJsonObject>* HeaderObject = nullptr;
	if (!RootObject->TryGetObjectField(TEXT("Header"), HeaderObject) || !HeaderObject || !HeaderObject->IsValid())
	{
		OutError = TEXT("Header is missing or invalid.");
		return false;
	}

	double StoredFormatVersion = 0.0;
	if (!(*HeaderObject)->TryGetNumberField(TEXT("FormatVersion"), StoredFormatVersion) || StoredFormatVersion != TerSaveGame::FormatVersion)
	{
		OutError = FString::Printf(TEXT("Header.FormatVersion must be %d."), TerSaveGame::FormatVersion);
		return false;
	}

	FString SavedAtUtc;
	FDateTime SavedAt;
	if (!(*HeaderObject)->TryGetStringField(TEXT("SavedAtUtc"), SavedAtUtc) || !FDateTime::ParseIso8601(*SavedAtUtc, SavedAt))
	{
		OutError = TEXT("Header.SavedAtUtc must be an ISO-8601 timestamp.");
		return false;
	}

	OutMetadata.SavedAtUtc = SavedAt;
	FString SaveDataReasonName;
	if ((*HeaderObject)->TryGetStringField(TEXT("SaveDataReason"), SaveDataReasonName))
	{
		OutMetadata.SaveDataReason = FGameplayTag::RequestGameplayTag(FName(*SaveDataReasonName), false);
		if (!OutMetadata.SaveDataReason.IsValid())
		{
			OutError = TEXT("Header.SaveDataReason must be a valid GameplayTag.");
			return false;
		}
	}
	else
	{
		FString SavedReason;
		if (!(*HeaderObject)->TryGetStringField(TEXT("Reason"), SavedReason)
			|| (SavedReason != TEXT("Manual") && SavedReason != TEXT("Auto")))
		{
			OutError = TEXT("Header.Reason must be 'Manual' or 'Auto' when Header.SaveDataReason is absent.");
			return false;
		}

		OutMetadata.SaveDataReason = SavedReason == TEXT("Manual")
			? TerSaveTags::Reason_Save_Manual
			: TerSaveTags::Reason_Save_Auto;
	}

	const TSharedPtr<FJsonObject>* CategoriesObject = nullptr;
	if (!RootObject->TryGetObjectField(TEXT("Categories"), CategoriesObject) || !CategoriesObject || !CategoriesObject->IsValid())
	{
		OutError = TEXT("Categories is missing or invalid.");
		return false;
	}
	if ((*CategoriesObject)->Values.IsEmpty())
	{
		OutError = TEXT("Categories must contain at least one saved section.");
		return false;
	}

	TArray<FRegisteredSaveSection> RegisteredSections;
	GetSortedRegisteredSaveSections(RegisteredSections);
	TSet<FString> RegisteredSectionKeys;
	TSet<FString> RegisteredCategoryNames;
	for (const FRegisteredSaveSection& RegisteredSection : RegisteredSections)
	{
		RegisteredSectionKeys.Add(MakeSaveSectionKey(RegisteredSection.Category, RegisteredSection.Section));
		RegisteredCategoryNames.Add(RegisteredSection.Category.ToString());
	}

	TMap<FString, TSharedPtr<FJsonObject>> StoredSectionObjects;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& CategoryPair : (*CategoriesObject)->Values)
	{
		const TSharedPtr<FJsonObject> CategoryObject = CategoryPair.Value.IsValid() ? CategoryPair.Value->AsObject() : nullptr;
		if (!CategoryObject.IsValid())
		{
			if (!RegisteredCategoryNames.Contains(CategoryPair.Key))
			{
				UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame ignoring unregistered saved category '%s'."), *CategoryPair.Key);
				continue;
			}

			OutError = FString::Printf(TEXT("Categories.%s must be a JSON object."), *CategoryPair.Key);
			return false;
		}

		for (const TPair<FString, TSharedPtr<FJsonValue>>& SectionPair : CategoryObject->Values)
		{
			const FString Path = FString::Printf(TEXT("Categories.%s.%s"), *CategoryPair.Key, *SectionPair.Key);
			const FString Key = MakeSaveSectionKey(FName(*CategoryPair.Key), FName(*SectionPair.Key));
			if (!RegisteredSectionKeys.Contains(Key))
			{
				UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame ignoring unregistered saved section '%s'."), *Path);
				continue;
			}

			const TSharedPtr<FJsonObject> SectionObject = SectionPair.Value.IsValid() ? SectionPair.Value->AsObject() : nullptr;
			if (!SectionObject.IsValid())
			{
				OutError = FString::Printf(TEXT("%s must be a JSON object."), *Path);
				return false;
			}

			StoredSectionObjects.Add(Key, SectionObject);
		}
	}

	for (const FRegisteredSaveSection& RegisteredSection : RegisteredSections)
	{
		ITerSaveSectionParticipant* SaveSectionParticipant = Cast<ITerSaveSectionParticipant>(RegisteredSection.Participant.Get());
		check(SaveSectionParticipant);

		const FString Key = MakeSaveSectionKey(RegisteredSection.Category, RegisteredSection.Section);
		const FString Path = FString::Printf(TEXT("Categories.%s.%s"), *RegisteredSection.Category.ToString(), *RegisteredSection.Section.ToString());
		const TSharedPtr<FJsonObject>* StoredSectionObject = StoredSectionObjects.Find(Key);
		if (!StoredSectionObject)
		{
			OutPreparedSections.Add({ RegisteredSection, FString(), true });
			continue;
		}

		double StoredVersionNumber = 0.0;
		if (!(*StoredSectionObject)->TryGetNumberField(TEXT("Version"), StoredVersionNumber)
			|| StoredVersionNumber < 1.0
			|| StoredVersionNumber > static_cast<double>(MAX_int32)
			|| FMath::Frac(StoredVersionNumber) != 0.0)
		{
			OutError = FString::Printf(TEXT("%s.Version must be a positive int32."), *Path);
			return false;
		}

		const TSharedPtr<FJsonObject>* DataObject = nullptr;
		if (!(*StoredSectionObject)->TryGetObjectField(TEXT("Data"), DataObject) || !DataObject || !DataObject->IsValid())
		{
			OutError = FString::Printf(TEXT("%s.Data is missing or invalid."), *Path);
			return false;
		}

		FString DataJson;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> DataWriter = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&DataJson);
		if (!FJsonSerializer::Serialize((*DataObject).ToSharedRef(), DataWriter))
		{
			OutError = FString::Printf(TEXT("%s.Data could not be serialized for validation."), *Path);
			return false;
		}

		const int32 StoredVersion = static_cast<int32>(StoredVersionNumber);
		const int32 CurrentVersion = SaveSectionParticipant->GetSaveSectionVersion();
		if (StoredVersion > CurrentVersion)
		{
			OutError = FString::Printf(TEXT("%s.Version is %d, which is newer than supported version %d."), *Path, StoredVersion, CurrentVersion);
			return false;
		}

		for (int32 Version = StoredVersion; Version < CurrentVersion; ++Version)
		{
			FString MigrationError;
			if (!SaveSectionParticipant->MigrateSaveData(Version, DataJson, MigrationError))
			{
				OutError = FString::Printf(TEXT("%s migration from version %d failed: %s"), *Path, Version, *MigrationError);
				return false;
			}
		}

		OutPreparedSections.Add({ RegisteredSection, MoveTemp(DataJson), false });
	}

	return true;
}

bool UTerSaveGameSubsystem::PrepareAndValidateSaveSections(const TArray<FPreparedSaveSection>& PreparedSections, FString& OutError) const
{
	TArray<FPreparedSaveSection> SortedSections = PreparedSections;
	SortedSections.Sort([](const FPreparedSaveSection& Left, const FPreparedSaveSection& Right)
	{
		const ITerSaveSectionParticipant* LeftParticipant = Cast<ITerSaveSectionParticipant>(Left.RegisteredSection.Participant.Get());
		const ITerSaveSectionParticipant* RightParticipant = Cast<ITerSaveSectionParticipant>(Right.RegisteredSection.Participant.Get());
		check(LeftParticipant && RightParticipant);

		if (LeftParticipant->GetSaveLoadPriority() != RightParticipant->GetSaveLoadPriority())
		{
			return LeftParticipant->GetSaveLoadPriority() < RightParticipant->GetSaveLoadPriority();
		}

		return MakeSaveSectionKey(Left.RegisteredSection.Category, Left.RegisteredSection.Section) < MakeSaveSectionKey(Right.RegisteredSection.Category, Right.RegisteredSection.Section);
	});

	for (const FPreparedSaveSection& PreparedSection : SortedSections)
	{
		ITerSaveSectionParticipant* SaveSectionParticipant = Cast<ITerSaveSectionParticipant>(PreparedSection.RegisteredSection.Participant.Get());
		check(SaveSectionParticipant);
		FString PrepareError;
		if (!SaveSectionParticipant->PrepareSaveData(PreparedSection.DataJson, PreparedSection.bResetToDefault, PrepareError))
		{
			OutError = FString::Printf(TEXT("Categories.%s.%s preparation failed: %s"), *PreparedSection.RegisteredSection.Category.ToString(), *PreparedSection.RegisteredSection.Section.ToString(), *PrepareError);
			DiscardPreparedSaveSections(PreparedSections);
			return false;
		}
	}

	for (const FPreparedSaveSection& PreparedSection : SortedSections)
	{
		const ITerSaveSectionParticipant* SaveSectionParticipant = Cast<ITerSaveSectionParticipant>(PreparedSection.RegisteredSection.Participant.Get());
		check(SaveSectionParticipant);
		FString ValidationError;
		if (!SaveSectionParticipant->ValidatePreparedSaveData(ValidationError))
		{
			OutError = FString::Printf(TEXT("Categories.%s.%s validation failed: %s"), *PreparedSection.RegisteredSection.Category.ToString(), *PreparedSection.RegisteredSection.Section.ToString(), *ValidationError);
			DiscardPreparedSaveSections(PreparedSections);
			return false;
		}
	}

	return true;
}

void UTerSaveGameSubsystem::ApplyPreparedSaveSections(const TArray<FPreparedSaveSection>& PreparedSections)
{
	TArray<FPreparedSaveSection> SortedSections = PreparedSections;
	SortedSections.Sort([](const FPreparedSaveSection& Left, const FPreparedSaveSection& Right)
	{
		const ITerSaveSectionParticipant* LeftParticipant = Cast<ITerSaveSectionParticipant>(Left.RegisteredSection.Participant.Get());
		const ITerSaveSectionParticipant* RightParticipant = Cast<ITerSaveSectionParticipant>(Right.RegisteredSection.Participant.Get());
		check(LeftParticipant && RightParticipant);

		if (LeftParticipant->GetSaveLoadPriority() != RightParticipant->GetSaveLoadPriority())
		{
			return LeftParticipant->GetSaveLoadPriority() < RightParticipant->GetSaveLoadPriority();
		}

		return MakeSaveSectionKey(Left.RegisteredSection.Category, Left.RegisteredSection.Section) < MakeSaveSectionKey(Right.RegisteredSection.Category, Right.RegisteredSection.Section);
	});

	for (const FPreparedSaveSection& PreparedSection : SortedSections)
	{
		ITerSaveSectionParticipant* SaveSectionParticipant = Cast<ITerSaveSectionParticipant>(PreparedSection.RegisteredSection.Participant.Get());
		check(SaveSectionParticipant);
		SaveSectionParticipant->ApplyPreparedSaveData();
	}

	DiscardPreparedSaveSections(PreparedSections);
	OnSaveSectionsApplied.Broadcast();
}

void UTerSaveGameSubsystem::DiscardPreparedSaveSections(const TArray<FPreparedSaveSection>& PreparedSections) const
{
	for (const FPreparedSaveSection& PreparedSection : PreparedSections)
	{
		if (ITerSaveSectionParticipant* SaveSectionParticipant = Cast<ITerSaveSectionParticipant>(PreparedSection.RegisteredSection.Participant.Get()))
		{
			SaveSectionParticipant->DiscardPreparedSaveData();
		}
	}
}

void UTerSaveGameSubsystem::GetSortedRegisteredSaveSections(TArray<FRegisteredSaveSection>& OutSections) const
{
	OutSections.Reset();
	for (const FRegisteredSaveSection& RegisteredSection : SaveSectionParticipants)
	{
		if (RegisteredSection.Participant.IsValid())
		{
			OutSections.Add(RegisteredSection);
		}
	}

	OutSections.Sort([](const FRegisteredSaveSection& Left, const FRegisteredSaveSection& Right)
	{
		return MakeSaveSectionKey(Left.Category, Left.Section) < MakeSaveSectionKey(Right.Category, Right.Section);
	});
}

void UTerSaveGameSubsystem::RemoveInvalidSaveSectionParticipants()
{
	SaveSectionParticipants.RemoveAll([](const FRegisteredSaveSection& RegisteredSection)
	{
		return !RegisteredSection.Participant.IsValid();
	});
}

FString UTerSaveGameSubsystem::MakeSaveSectionKey(const FName Category, const FName Section)
{
	return FString::Printf(TEXT("%s.%s"), *Category.ToString(), *Section.ToString());
}

bool UTerSaveGameSubsystem::IsValidSaveSectionName(const FName Name)
{
	if (Name.IsNone())
	{
		return false;
	}

	const FString NameString = Name.ToString();
	for (const TCHAR Character : NameString)
	{
		if (!FChar::IsAlnum(Character) && Character != TEXT('_') && Character != TEXT('-'))
		{
			return false;
		}
	}

	return true;
}

bool UTerSaveGameSubsystem::ReadSaveJson(const FString& SlotName, FString& OutJson, FString& OutError) const
{
	if (!IsValidSlotName(SlotName))
	{
		OutError = FString::Printf(TEXT("Slot name '%s' is invalid. Use only letters, numbers, '_' and '-'."), *SlotName);
		return false;
	}

	return ReadJsonFile(GetSavePath(SlotName), OutJson, OutError);
}

bool UTerSaveGameSubsystem::ReadJsonFile(const FString& Path, FString& OutJson, FString& OutError) const
{
	if (!FFileHelper::LoadFileToString(OutJson, *Path))
	{
		OutError = FString::Printf(TEXT("Could not read save '%s'."), *Path);
		return false;
	}

	return true;
}

FString UTerSaveGameSubsystem::GetSaveDirectory() const
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SaveGames"), TEXT("Ter"));
}

FString UTerSaveGameSubsystem::GetSavePath(const FString& SlotName) const
{
	return FPaths::Combine(GetSaveDirectory(), FString::Printf(TEXT("%s.json"), *SlotName));
}

FString UTerSaveGameSubsystem::GetBackupPath(const FString& SlotName) const
{
	return FPaths::Combine(GetSaveDirectory(), FString::Printf(TEXT("%s.bak.json"), *SlotName));
}

FString UTerSaveGameSubsystem::GetTemporaryPath(const FString& SlotName) const
{
	return FPaths::Combine(GetSaveDirectory(), FString::Printf(TEXT("%s.tmp.json"), *SlotName));
}

bool UTerSaveGameSubsystem::TryAllocateManualSlotName(FString& OutSlotName) const
{
	OutSlotName.Reset();
	for (int32 SlotIndex = 1; SlotIndex <= TerSaveGame::MaxManualSlots; ++SlotIndex)
	{
		const FString SlotName = GetManualSlotName(SlotIndex);
		if (!IFileManager::Get().FileExists(*GetSavePath(SlotName)))
		{
			OutSlotName = SlotName;
			return true;
		}
	}

	return false;
}

FString UTerSaveGameSubsystem::GetManualSlotName(const int32 SlotIndex)
{
	return SlotIndex >= 1 && SlotIndex <= TerSaveGame::MaxManualSlots
		? FString::Printf(TEXT("Save%d"), SlotIndex)
		: FString();
}

int32 UTerSaveGameSubsystem::GetManualSlotIndex(const FString& SlotName)
{
	for (int32 SlotIndex = 1; SlotIndex <= TerSaveGame::MaxManualSlots; ++SlotIndex)
	{
		if (SlotName == GetManualSlotName(SlotIndex))
		{
			return SlotIndex;
		}
	}

	return INDEX_NONE;
}

bool UTerSaveGameSubsystem::IsValidSlotName(const FString& SlotName) const
{
	if (SlotName.IsEmpty())
	{
		return false;
	}

	for (const TCHAR Character : SlotName)
	{
		if (!FChar::IsAlnum(Character) && Character != TEXT('_') && Character != TEXT('-'))
		{
			return false;
		}
	}

	return true;
}

bool UTerSaveGameSubsystem::RejectSavingDisabled(const FPendingSaveRequest& Request)
{
	FTerSaveOperationCompletedMessage CompletionMessage;
	CompletionMessage.RequestId = Request.RequestId;
	CompletionMessage.Operation = ETerSaveOperation::Save;
	CompletionMessage.Result = ETerSaveOperationResult::Rejected;
	CompletionMessage.SlotName = Request.SlotName;
	CompletionMessage.SlotIndex = GetManualSlotIndex(Request.SlotName);
	CompletionMessage.RequestReason = Request.RequestReason;
	CompletionMessage.SaveDataReason = Request.SaveDataReason;
	CompletionMessage.FailureReason = ETerSaveFailureReason::SavingDisabled;
	CompletionMessage.DiagnosticMessage = TEXT("The current runtime is isolated from save data.");

	// Expected in an isolated session (for example, every learned skill requests a save), so not a warning.
	UE_LOG(LogTer, Log, TEXT("Ter.SaveGame: %s"), *CompletionMessage.DiagnosticMessage);
	BroadcastSaveOperationCompleted(CompletionMessage);
	return false;
}

bool UTerSaveGameSubsystem::RejectRuntimeNotReady(const ETerSaveOperation Operation, const FString& SlotName, const FGameplayTag RequestReason, const FGameplayTag SaveDataReason, const FGuid RequestId)
{
	FTerSaveOperationCompletedMessage CompletionMessage;
	CompletionMessage.RequestId = RequestId;
	CompletionMessage.Operation = Operation;
	CompletionMessage.Result = ETerSaveOperationResult::Rejected;
	CompletionMessage.SlotName = SlotName;
	CompletionMessage.SlotIndex = GetManualSlotIndex(SlotName);
	CompletionMessage.RequestReason = RequestReason;
	CompletionMessage.SaveDataReason = SaveDataReason;
	CompletionMessage.FailureReason = ETerSaveFailureReason::RuntimeNotReady;
	CompletionMessage.DiagnosticMessage = TEXT("Save runtime is not ready.");
	UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame: %s"), *CompletionMessage.DiagnosticMessage);
	BroadcastSaveOperationCompleted(CompletionMessage);
	return false;
}
