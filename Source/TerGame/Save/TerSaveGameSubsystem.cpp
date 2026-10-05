// Copyright Epic Games, Inc. All Rights Reserved.

#include "Save/TerSaveGameSubsystem.h"

#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSaveGameSubsystem)

namespace TerSaveGame
{
	constexpr int32 FormatVersion = 1;
	constexpr int32 DebugDummyVersion = 1;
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
		if (!Args.IsEmpty())
		{
			LogConsoleUsage(TEXT("Ter.SaveGame.Save"), TEXT("Ter.SaveGame.Save"));
			return;
		}

		if (UTerSaveGameSubsystem* SaveSubsystem = GetSaveSubsystem(World))
		{
			SaveSubsystem->RequestManualSave();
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
			SaveSubsystem->LoadSave(Args[0]);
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

	void SetDummyCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() != 1)
		{
			LogConsoleUsage(TEXT("Ter.SaveGame.SetDummy"), TEXT("Ter.SaveGame.SetDummy <Value>"));
			return;
		}

		int32 Value = 0;
		if (!LexTryParseString(Value, *Args[0]))
		{
			UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame.SetDummy: '%s' is not an integer."), *Args[0]);
			return;
		}

		if (UTerSaveGameSubsystem* SaveSubsystem = GetSaveSubsystem(World))
		{
			SaveSubsystem->SetDummyValue(Value);
		}
	}

	void GetDummyCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (!Args.IsEmpty())
		{
			LogConsoleUsage(TEXT("Ter.SaveGame.GetDummy"), TEXT("Ter.SaveGame.GetDummy"));
			return;
		}

		if (const UTerSaveGameSubsystem* SaveSubsystem = GetSaveSubsystem(World))
		{
			UE_LOG(LogTer, Log, TEXT("Ter.SaveGame DummyValue=%d."), SaveSubsystem->GetDummyValue());
		}
	}

#if !UE_BUILD_SHIPPING
	FAutoConsoleCommandWithWorldAndArgs SaveConsoleCommand(
		TEXT("Ter.SaveGame.Save"),
		TEXT("Creates the next numbered Ter development save."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SaveCommand));

	FAutoConsoleCommandWithWorldAndArgs AutoSaveConsoleCommand(
		TEXT("Ter.SaveGame.SaveAuto"),
		TEXT("Overwrites the Ter development automatic save."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AutoSaveCommand));

	FAutoConsoleCommandWithWorldAndArgs LoadConsoleCommand(
		TEXT("Ter.SaveGame.Load"),
		TEXT("Synchronously loads a Ter development save by slot name."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LoadCommand));

	FAutoConsoleCommandWithWorldAndArgs DumpConsoleCommand(
		TEXT("Ter.SaveGame.Dump"),
		TEXT("Logs the JSON of a Ter development save by slot name."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&DumpCommand));

	FAutoConsoleCommandWithWorldAndArgs SetDummyConsoleCommand(
		TEXT("Ter.SaveGame.SetDummy"),
		TEXT("Sets the runtime dummy save value."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SetDummyCommand));

	FAutoConsoleCommandWithWorldAndArgs GetDummyConsoleCommand(
		TEXT("Ter.SaveGame.GetDummy"),
		TEXT("Logs the runtime dummy save value."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GetDummyCommand));
#endif
}

bool UTerSaveGameSubsystem::RequestManualSave()
{
	return RequestSave(ETerSaveReason::Manual);
}

bool UTerSaveGameSubsystem::RequestAutoSave()
{
	return RequestSave(ETerSaveReason::Auto);
}

bool UTerSaveGameSubsystem::LoadSave(const FString& SlotName)
{
	if (bSaveInProgress)
	{
		const FString Message = TEXT("Load rejected because an asynchronous save is in progress.");
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame: %s"), *Message);
		OnLoadCompleted.Broadcast(false, Message);
		return false;
	}

	FString Json;
	FString Error;
	FString PrimaryError;
	int32 LoadedDummyValue = 0;
	bool bLoadedFromBackup = false;
	if (!ReadSaveJson(SlotName, Json, PrimaryError) || !ParseSaveJson(Json, LoadedDummyValue, PrimaryError))
	{
		FString BackupJson;
		FString BackupError;
		bool bBackupValid = false;
		if (!IsValidSlotName(SlotName))
		{
			BackupError = TEXT("Backup was not attempted because the slot name is invalid.");
		}
		else
		{
			bBackupValid = ReadJsonFile(GetBackupPath(SlotName), BackupJson, BackupError)
				&& ParseSaveJson(BackupJson, LoadedDummyValue, BackupError);
		}
		if (!bBackupValid)
		{
			Error = FString::Printf(TEXT("Primary save failed: %s Backup failed: %s"), *PrimaryError, *BackupError);
			UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame load failed for '%s': %s"), *SlotName, *Error);
			OnLoadCompleted.Broadcast(false, Error);
			return false;
		}
		bLoadedFromBackup = true;
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame primary '%s' was invalid; loaded '%s' instead. Primary error: %s"),
			*GetSavePath(SlotName), *GetBackupPath(SlotName), *PrimaryError);
	}

	DummyValue = LoadedDummyValue;
	const FString Message = FString::Printf(
		TEXT("Loaded '%s'%s synchronously. DummyValue=%d."),
		*SlotName,
		bLoadedFromBackup ? TEXT(" from backup") : TEXT(""),
		DummyValue);
	UE_LOG(LogTer, Log, TEXT("Ter.SaveGame: %s"), *Message);
	OnLoadCompleted.Broadcast(true, Message);
	return true;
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

void UTerSaveGameSubsystem::SetDummyValue(const int32 InDummyValue)
{
	DummyValue = InDummyValue;
	UE_LOG(LogTer, Log, TEXT("Ter.SaveGame DummyValue set to %d."), DummyValue);
}

int32 UTerSaveGameSubsystem::GetDummyValue() const
{
	return DummyValue;
}

bool UTerSaveGameSubsystem::IsSaveInProgress() const
{
	return bSaveInProgress;
}

bool UTerSaveGameSubsystem::RequestSave(const ETerSaveReason Reason)
{
	const FPendingSaveRequest Request{ Reason };
	if (bSaveInProgress)
	{
		PendingSaveRequest = Request;
		UE_LOG(LogTer, Log, TEXT("Ter.SaveGame queued a %s save request."), Reason == ETerSaveReason::Manual ? TEXT("manual") : TEXT("automatic"));
		return true;
	}

	StartSave(Request);
	return true;
}

void UTerSaveGameSubsystem::StartSave(const FPendingSaveRequest& Request)
{
	const FString SlotName = Request.Reason == ETerSaveReason::Manual ? AllocateManualSlotName() : TerSaveGame::AutoSaveSlotName;
	const FString Json = BuildSaveJson(Request.Reason);
	const FString MainPath = GetSavePath(SlotName);
	const FString BackupPath = GetBackupPath(SlotName);
	const FString TemporaryPath = GetTemporaryPath(SlotName);

	if (!IFileManager::Get().MakeDirectory(*GetSaveDirectory(), true))
	{
		const FString Message = FString::Printf(TEXT("Could not create save directory '%s'."), *GetSaveDirectory());
		UE_LOG(LogTer, Error, TEXT("Ter.SaveGame save failed: %s"), *Message);
		OnSaveCompleted.Broadcast(false, Message);
		return;
	}

	bSaveInProgress = true;
	TWeakObjectPtr<UTerSaveGameSubsystem> WeakThis(this);
	Async(EAsyncExecution::ThreadPool, [WeakThis, Json, MainPath, BackupPath, TemporaryPath, SlotName]()
	{
		bool bSuccess = FFileHelper::SaveStringToFile(Json, *TemporaryPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		FString Message;
		IFileManager& FileManager = IFileManager::Get();

		if (!bSuccess)
		{
			Message = FString::Printf(TEXT("Could not write temporary save '%s'."), *TemporaryPath);
		}
		else if (FileManager.FileExists(*MainPath) && FileManager.Copy(*BackupPath, *MainPath, true, true) != COPY_OK)
		{
			FileManager.Delete(*TemporaryPath, false, true, true);
			bSuccess = false;
			Message = FString::Printf(TEXT("Could not back up save '%s'."), *MainPath);
		}
		else if (!FileManager.Move(*MainPath, *TemporaryPath, true, true, true, true))
		{
			FileManager.Delete(*TemporaryPath, false, true, true);
			bSuccess = false;
			Message = FString::Printf(TEXT("Could not replace save '%s'."), *MainPath);
		}
		else
		{
			Message = FString::Printf(TEXT("Saved '%s'."), *SlotName);
		}

		AsyncTask(ENamedThreads::GameThread, [WeakThis, bSuccess, Message]()
		{
			if (UTerSaveGameSubsystem* SaveSubsystem = WeakThis.Get())
			{
				SaveSubsystem->HandleSaveCompleted(bSuccess, Message);
			}
		});
	});
}

void UTerSaveGameSubsystem::HandleSaveCompleted(const bool bSuccess, const FString& Message)
{
	bSaveInProgress = false;
	if (bSuccess)
	{
		UE_LOG(LogTer, Log, TEXT("Ter.SaveGame: %s"), *Message);
	}
	else
	{
		UE_LOG(LogTer, Error, TEXT("Ter.SaveGame: %s"), *Message);
	}
	OnSaveCompleted.Broadcast(bSuccess, Message);

	if (PendingSaveRequest.IsSet())
	{
		const FPendingSaveRequest NextRequest = PendingSaveRequest.GetValue();
		PendingSaveRequest.Reset();
		StartSave(NextRequest);
	}
}

FString UTerSaveGameSubsystem::BuildSaveJson(const ETerSaveReason Reason) const
{
	TSharedRef<FJsonObject> RootObject = MakeShared<FJsonObject>();

	TSharedRef<FJsonObject> HeaderObject = MakeShared<FJsonObject>();
	HeaderObject->SetNumberField(TEXT("FormatVersion"), TerSaveGame::FormatVersion);
	HeaderObject->SetStringField(TEXT("SavedAtUtc"), FDateTime::UtcNow().ToIso8601());
	HeaderObject->SetStringField(TEXT("Reason"), Reason == ETerSaveReason::Manual ? TEXT("Manual") : TEXT("Auto"));
	RootObject->SetObjectField(TEXT("Header"), HeaderObject);

	TSharedRef<FJsonObject> CategoriesObject = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> DebugObject = MakeShared<FJsonObject>();
	TSharedRef<FJsonObject> DummyObject = MakeShared<FJsonObject>();
	DummyObject->SetNumberField(TEXT("Version"), TerSaveGame::DebugDummyVersion);
	TSharedRef<FJsonObject> DummyDataObject = MakeShared<FJsonObject>();
	DummyDataObject->SetNumberField(TEXT("Value"), DummyValue);
	DummyObject->SetObjectField(TEXT("Data"), DummyDataObject);
	DebugObject->SetObjectField(TEXT("Dummy"), DummyObject);
	CategoriesObject->SetObjectField(TEXT("Debug"), DebugObject);
	RootObject->SetObjectField(TEXT("Categories"), CategoriesObject);

	FString Json;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Json);
	FJsonSerializer::Serialize(RootObject, Writer);
	return Json;
}

bool UTerSaveGameSubsystem::ParseSaveJson(const FString& Json, int32& OutDummyValue, FString& OutError) const
{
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

	FString SavedReason;
	if (!(*HeaderObject)->TryGetStringField(TEXT("Reason"), SavedReason)
		|| (SavedReason != TEXT("Manual") && SavedReason != TEXT("Auto")))
	{
		OutError = TEXT("Header.Reason must be 'Manual' or 'Auto'.");
		return false;
	}

	const TSharedPtr<FJsonObject>* CategoriesObject = nullptr;
	const TSharedPtr<FJsonObject>* DebugObject = nullptr;
	const TSharedPtr<FJsonObject>* DummyObject = nullptr;
	const TSharedPtr<FJsonObject>* DummyDataObject = nullptr;
	if (!RootObject->TryGetObjectField(TEXT("Categories"), CategoriesObject) || !CategoriesObject || !CategoriesObject->IsValid()
		|| !(*CategoriesObject)->TryGetObjectField(TEXT("Debug"), DebugObject) || !DebugObject || !DebugObject->IsValid()
		|| !(*DebugObject)->TryGetObjectField(TEXT("Dummy"), DummyObject) || !DummyObject || !DummyObject->IsValid()
		|| !(*DummyObject)->TryGetObjectField(TEXT("Data"), DummyDataObject) || !DummyDataObject || !DummyDataObject->IsValid())
	{
		OutError = TEXT("Categories.Debug.Dummy.Data is missing or invalid.");
		return false;
	}

	double StoredDummyVersion = 0.0;
	if (!(*DummyObject)->TryGetNumberField(TEXT("Version"), StoredDummyVersion) || StoredDummyVersion != TerSaveGame::DebugDummyVersion)
	{
		OutError = FString::Printf(TEXT("Categories.Debug.Dummy.Version must be %d."), TerSaveGame::DebugDummyVersion);
		return false;
	}

	double StoredDummyValue = 0.0;
	if (!(*DummyDataObject)->TryGetNumberField(TEXT("Value"), StoredDummyValue)
		|| StoredDummyValue < static_cast<double>(MIN_int32)
		|| StoredDummyValue > static_cast<double>(MAX_int32)
		|| FMath::Frac(StoredDummyValue) != 0.0)
	{
		OutError = TEXT("Categories.Debug.Dummy.Data.Value must be an int32.");
		return false;
	}

	OutDummyValue = static_cast<int32>(StoredDummyValue);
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

FString UTerSaveGameSubsystem::AllocateManualSlotName() const
{
	int32 HighestSlotNumber = 0;
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *FPaths::Combine(GetSaveDirectory(), TEXT("Save*.json")), true, false);
	for (const FString& FileName : Files)
	{
		const FString BaseName = FPaths::GetBaseFilename(FileName);
		if (!BaseName.StartsWith(TEXT("Save"), ESearchCase::IgnoreCase))
		{
			continue;
		}

		int32 SlotNumber = 0;
		const FString NumberText = BaseName.RightChop(4);
		if (LexTryParseString(SlotNumber, *NumberText) && SlotNumber > HighestSlotNumber)
		{
			HighestSlotNumber = SlotNumber;
		}
	}

	return FString::Printf(TEXT("Save%d"), HighestSlotNumber + 1);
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
