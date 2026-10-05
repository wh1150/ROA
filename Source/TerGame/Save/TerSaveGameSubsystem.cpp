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
#include "Save/TerSaveSectionSerialization.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSaveGameSubsystem)

namespace TerSaveGame
{
	constexpr int32 FormatVersion = 1;
	constexpr int32 DebugDummyVersion = 2;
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

void UTerSaveGameSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	RegisterSaveSectionParticipant(this);
}

void UTerSaveGameSubsystem::Deinitialize()
{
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
	TArray<FPreparedSaveSection> PreparedSections;
	bool bLoadedFromBackup = false;
	if (!ReadSaveJson(SlotName, Json, PrimaryError) || !ParseSaveJson(Json, PreparedSections, PrimaryError))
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
				&& ParseSaveJson(BackupJson, PreparedSections, BackupError);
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

	ApplyPreparedSaveSections(PreparedSections);
	const FString Message = FString::Printf(
		TEXT("Loaded '%s'%s synchronously."),
		*SlotName,
		bLoadedFromBackup ? TEXT(" from backup") : TEXT(""));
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
	FString Json;
	FString BuildError;
	if (!BuildSaveJson(Request.Reason, Json, BuildError))
	{
		const FString Message = FString::Printf(TEXT("Could not build save '%s': %s"), *SlotName, *BuildError);
		UE_LOG(LogTer, Error, TEXT("Ter.SaveGame save failed: %s"), *Message);
		OnSaveCompleted.Broadcast(false, Message);
		return;
	}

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

bool UTerSaveGameSubsystem::BuildSaveJson(const ETerSaveReason Reason, FString& OutJson, FString& OutError) const
{
	TSharedRef<FJsonObject> RootObject = MakeShared<FJsonObject>();

	TSharedRef<FJsonObject> HeaderObject = MakeShared<FJsonObject>();
	HeaderObject->SetNumberField(TEXT("FormatVersion"), TerSaveGame::FormatVersion);
	HeaderObject->SetStringField(TEXT("SavedAtUtc"), FDateTime::UtcNow().ToIso8601());
	HeaderObject->SetStringField(TEXT("Reason"), Reason == ETerSaveReason::Manual ? TEXT("Manual") : TEXT("Auto"));
	RootObject->SetObjectField(TEXT("Header"), HeaderObject);

	TSharedRef<FJsonObject> CategoriesObject = MakeShared<FJsonObject>();

	TMap<FName, TSharedRef<FJsonObject>> CategoryObjects;
	TArray<FRegisteredSaveSection> RegisteredSections;
	GetSortedRegisteredSaveSections(RegisteredSections);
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

		TSharedRef<FJsonObject>& CategoryObject = CategoryObjects.FindOrAdd(RegisteredSection.Category, MakeShared<FJsonObject>());
		TSharedRef<FJsonObject> SectionObject = MakeShared<FJsonObject>();
		SectionObject->SetNumberField(TEXT("Version"), SaveSectionParticipant->GetSaveSectionVersion());
		SectionObject->SetObjectField(TEXT("Data"), DataObject.ToSharedRef());
		CategoryObject->SetObjectField(RegisteredSection.Section.ToString(), SectionObject);
	}

	for (const TPair<FName, TSharedRef<FJsonObject>>& CategoryPair : CategoryObjects)
	{
		CategoriesObject->SetObjectField(CategoryPair.Key.ToString(), CategoryPair.Value);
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

bool UTerSaveGameSubsystem::ParseSaveJson(const FString& Json, TArray<FPreparedSaveSection>& OutPreparedSections, FString& OutError) const
{
	OutPreparedSections.Reset();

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
	if (!RootObject->TryGetObjectField(TEXT("Categories"), CategoriesObject) || !CategoriesObject || !CategoriesObject->IsValid())
	{
		OutError = TEXT("Categories is missing or invalid.");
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

		FString ValidationError;
		if (!SaveSectionParticipant->ValidateSaveData(DataJson, ValidationError))
		{
			OutError = FString::Printf(TEXT("%s validation failed: %s"), *Path, *ValidationError);
			return false;
		}

		OutPreparedSections.Add({ RegisteredSection, MoveTemp(DataJson), false });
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
		if (PreparedSection.bResetToDefault)
		{
			SaveSectionParticipant->ResetSaveDataToDefault();
		}
		else
		{
			SaveSectionParticipant->ApplySaveData(PreparedSection.DataJson);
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

FName UTerSaveGameSubsystem::GetSaveCategory() const
{
	return FName(TEXT("Debug"));
}

FName UTerSaveGameSubsystem::GetSaveSectionName() const
{
	return FName(TEXT("Dummy"));
}

int32 UTerSaveGameSubsystem::GetSaveSectionVersion() const
{
	return TerSaveGame::DebugDummyVersion;
}

bool UTerSaveGameSubsystem::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	FTerDebugDummySaveData SaveData;
	SaveData.Value = DummyValue;
	SaveData.Revision = TerSaveGame::DebugDummyVersion;
	return FTerSaveSectionSerialization::StructToJson(FTerDebugDummySaveData::StaticStruct(), &SaveData, OutDataJson, OutError);
}

bool UTerSaveGameSubsystem::ValidateSaveData(const FString& DataJson, FString& OutError) const
{
	FTerDebugDummySaveData SaveData;
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerDebugDummySaveData::StaticStruct(), &SaveData, OutError))
	{
		return false;
	}

	if (SaveData.Revision != TerSaveGame::DebugDummyVersion)
	{
		OutError = FString::Printf(TEXT("Data.Revision must be %d."), TerSaveGame::DebugDummyVersion);
		return false;
	}

	return true;
}

bool UTerSaveGameSubsystem::MigrateSaveData(const int32 FromVersion, FString& InOutDataJson, FString& OutError)
{
	if (FromVersion != 1)
	{
		OutError = FString::Printf(TEXT("No migration is available from version %d."), FromVersion);
		return false;
	}

	FTerDebugDummySaveData SaveData;
	if (!FTerSaveSectionSerialization::JsonToStruct(InOutDataJson, FTerDebugDummySaveData::StaticStruct(), &SaveData, OutError))
	{
		return false;
	}

	SaveData.Revision = TerSaveGame::DebugDummyVersion;
	return FTerSaveSectionSerialization::StructToJson(FTerDebugDummySaveData::StaticStruct(), &SaveData, InOutDataJson, OutError);
}

void UTerSaveGameSubsystem::ApplySaveData(const FString& DataJson)
{
	FTerDebugDummySaveData SaveData;
	FString Error;
	const bool bDeserialized = FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerDebugDummySaveData::StaticStruct(), &SaveData, Error);
	checkf(bDeserialized, TEXT("Save data was applied without successful validation: %s"), *Error);
	DummyValue = SaveData.Value;
}

void UTerSaveGameSubsystem::ResetSaveDataToDefault()
{
	DummyValue = 0;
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
