#include "NKMTextAuthoring.h"
#include "NKMLocalizationPublishTransaction.h"
#include "NKMLocalizationOneClickPipeline.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/Linker.h"
#include "UObject/MetaData.h"
#include "NKMLocalizationSourceReader.h"
#include "NKMLocalizationSourceWriter.h"
#include "NKMLocalizationTextIndex.h"
#include "NKMLocalizationValidator.h"
#include "NKMStringTableSynchronizer.h"
#include "NKMTextIdentityMigration.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	bool RestoreTextAuthoringFile(const FString& Path, const FString& Backup)
	{
		const FString Temporary = Path + TEXT(".rollback-") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const bool bRestored = IFileManager::Get().Copy(*Temporary, *Backup, false, false) == COPY_OK
			&& IFileManager::Get().Move(*Path, *Temporary, true, false);
		IFileManager::Get().Delete(*Temporary, false, false);
		return bRestored;
	}
	bool RestoreBytes(const FString& Path, const TArray<uint8>& Bytes)
	{
		const FString Temporary = Path + TEXT(".rollback-") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const bool bRestored = FFileHelper::SaveArrayToFile(Bytes, *Temporary) && IFileManager::Get().Move(*Path, *Temporary, true, false);
		IFileManager::Get().Delete(*Temporary, false, false);
		return bRestored;
	}

	FString Signature(const FNKMTextBindingProfile& Profile)
	{
		FString Text;
		FNKMTextBindingProfile::StaticStruct()->ExportText(Text, &Profile, nullptr, nullptr, PPF_None, nullptr);
		return Text;
	}

	bool SnapshotValid(const FNKMTextAuthoringSession& Session, FNKMLocalizationResult& Result)
	{
		const auto* Profile = GetDefault<UNKMLocalizationSettings>()->FindTextBindingProfile(Session.Profile.ProfileName);
		FString Current;
		const bool bExists = IFileManager::Get().FileExists(*Session.SourcePath);
		const FString ExpectedPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(),
			GetDefault<UNKMLocalizationSettings>()->GetNormalizedAuthoringSourceRoot() / Session.Profile.AuthoringSourceFile);
		if (!Profile || Signature(*Profile) != Session.ProfileSnapshot || !FPaths::IsSamePath(ExpectedPath, Session.SourcePath)
			|| bExists != Session.bSourceExisted || (bExists && (!FFileHelper::LoadFileToString(Current, *Session.SourcePath) || Current != Session.OriginalJson)))
		{ Result.AddError(TEXT("NKMLOC_AUTHOR_CONFLICT"), TEXT("Profile or source changed after opening. Save a draft, reopen, and review changes.")); return false; }
		return true;
	}
}

bool FNKMTextAuthoring::Open(const FName ProfileName, FNKMTextAuthoringSession& Session, FNKMLocalizationResult& Result)
{
	Session = {};
	const auto* Settings = GetDefault<UNKMLocalizationSettings>();
	const auto* Profile = Settings->FindTextBindingProfile(ProfileName);
	if (!Profile || Profile->AuthoringSourceFile.IsEmpty() || Profile->Fields.IsEmpty())
	{ Result.AddError(TEXT("NKMLOC_AUTHOR_PROFILE"), TEXT("Choose a profile with fields and a source JSON filename.")); return false; }
	Session.Profile = *Profile;
	Session.ProfileSnapshot = Signature(*Profile);
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Settings->GetNormalizedAuthoringSourceRoot());
	Session.SourcePath = FPaths::ConvertRelativePathToFull(Root / Profile->AuthoringSourceFile);
	FPaths::CollapseRelativeDirectories(Session.SourcePath);
	if (!FPaths::IsUnderDirectory(Session.SourcePath, Root) || FPaths::GetExtension(Session.SourcePath) != TEXT("json"))
	{ Result.AddError(TEXT("NKMLOC_AUTHOR_PATH"), TEXT("Profile JSON must be inside the registered authoring root.")); return false; }
	Session.bSourceExisted = IFileManager::Get().FileExists(*Session.SourcePath);
	if (Session.bSourceExisted)
	{
		if (!FFileHelper::LoadFileToString(Session.OriginalJson, *Session.SourcePath)
			|| !FNKMLocalizationSourceReader::ParseJson(Session.OriginalJson, {}, Session.Document, Result)) { return false; }
	}
	else
	{
		Session.Document.Target = Settings->LocalizationTargetName;
		Session.Document.NativeCulture = Settings->NativeCulture;
	}
	return Reconcile(Session, Result);
}

bool FNKMTextAuthoring::Reconcile(FNKMTextAuthoringSession& Session, FNKMLocalizationResult& Result)
{
	auto Provider = FNKMLocalizationRecordProviderFactory::Create(Session.Profile, {}, Result);
	TArray<FNKMLocalizationRecord> Records;
	if (!Provider || !Provider->EnumerateRecords(Records, Result)) { return false; }
	Session.Records = MoveTemp(Records);
	auto* Table = Session.Document.Tables.FindByPredicate([&](const auto& T) { return T.Id == Session.Profile.TableId.ToString(); });
	if (!Table)
	{
		Table = &Session.Document.Tables.AddDefaulted_GetRef();
		Table->Id = Session.Profile.TableId.ToString();
		Table->AssetPath = GetDefault<UNKMLocalizationSettings>()->MakeConventionalTablePackagePath(Session.Profile.TableId);
	}
	TSet<FString> Keys;
	for (const auto& Record : Session.Records)
	{
		for (const auto& Field : Session.Profile.Fields)
		{
			FString Key;
			if (!UNKMLocalizationSettings::TryMakeBindingKey(Session.Profile, Record.Id, Field.FieldName, Key)
				|| !FNKMLocalizationValidator::IsValidTextKey(Key) || Keys.Contains(Key.ToLower()))
			{ Result.AddError(TEXT("NKMLOC_AUTHOR_KEY"), TEXT("Invalid or duplicate generated key for record: ") + Record.Id.ToString(), Table->Id, Key); continue; }
			Keys.Add(Key.ToLower());
			auto* Entry = Table->Entries.FindByPredicate([&](const auto& E) { return E.Key.Equals(Key, ESearchCase::IgnoreCase); });
			if (Entry && (Entry->Key != Key || (!Entry->MetaData.FindRef(TEXT("BindingProfile")).IsEmpty()
				&& Entry->MetaData.FindRef(TEXT("BindingProfile")) != Session.Profile.ProfileName.ToString())))
			{ Result.AddError(TEXT("NKMLOC_AUTHOR_OWNER"), TEXT("Key belongs to another profile or uses different casing."), Table->Id, Key); continue; }
			if (!Entry) { Entry = &Table->Entries.AddDefaulted_GetRef(); Entry->Key = Key; }
			Entry->MetaData.Add(TEXT("BindingProfile"), Session.Profile.ProfileName.ToString());
			Entry->MetaData.Add(TEXT("RecordId"), Record.Id.ToString());
			Entry->MetaData.Add(TEXT("Field"), Field.FieldName.ToString());
		}
	}
	return !Result.HasErrors();
}

bool FNKMTextAuthoring::ImportSourceColumns(FNKMTextAuthoringSession& Session, const TMap<FName, FName>& Columns,
	bool bOverwrite, int32& Changed, FNKMLocalizationResult& Result)
{
	Changed = 0;
	if (!SnapshotValid(Session, Result)) { return false; }
	if (Columns.IsEmpty()) { Result.AddError(TEXT("NKMLOC_AUTHOR_COLUMN"), TEXT("Select at least one source column.")); return false; }
	TMap<FName, TMap<FName, FString>> Texts;
	if (!FNKMLocalizationRecordProviderFactory::ReadDataTableTextColumns(Session.Profile, Columns, Texts, Result)) { return false; }
	FNKMTextAuthoringSession Candidate = Session;
	if (!Reconcile(Candidate, Result)) { return false; }
	auto* Table = Candidate.Document.Tables.FindByPredicate([&](const auto& T) { return T.Id == Candidate.Profile.TableId.ToString(); });
	for (const auto& Record : Texts)
	{
		for (const auto& Field : Record.Value)
		{
			FString Key;
			UNKMLocalizationSettings::TryMakeBindingKey(Candidate.Profile, Record.Key, Field.Key, Key);
			auto* Entry = Table->Entries.FindByPredicate([&](const auto& E) { return E.Key == Key; });
			// An empty upstream cell never erases authored text, even in overwrite mode.
			if (Entry && !Field.Value.TrimStartAndEnd().IsEmpty() && Entry->SourceString != Field.Value
				&& (bOverwrite || Entry->SourceString.TrimStartAndEnd().IsEmpty()))
			{ Entry->SourceString = Field.Value; ++Changed; }
		}
	}
	Session = MoveTemp(Candidate);
	return true;
}

FString FNKMTextAuthoring::DraftPath(const FNKMTextAuthoringSession& Session)
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("NKMLocalization/Drafts")
		/ (FMD5::HashAnsiString(*(Session.SourcePath + Session.Profile.ProfileName.ToString())) + TEXT(".json"));
}

bool FNKMTextAuthoring::SaveDraft(const FNKMTextAuthoringSession& Session, FNKMLocalizationResult& Result)
{
	FString Body;
	if (!FNKMLocalizationSourceWriter::SerializeStructuredJson(Session.Document, Body, Result)) { return false; }
	auto Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("profile"), Session.ProfileSnapshot);
	Root->SetStringField(TEXT("base"), FMD5::HashAnsiString(*Session.OriginalJson));
	Root->SetStringField(TEXT("document"), Body);
	FString Json;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json));
	const FString Path = DraftPath(Session);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	if (!FFileHelper::SaveStringToFile(Json, *(Path + TEXT(".tmp")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		|| !IFileManager::Get().Move(*Path, *(Path + TEXT(".tmp")), true, false))
	{ Result.AddError(TEXT("NKMLOC_AUTHOR_DRAFT"), TEXT("Cannot save draft: ") + Path); return false; }
	return true;
}

bool FNKMTextAuthoring::RestoreDraft(FNKMTextAuthoringSession& Session, FNKMLocalizationResult& Result)
{
	FString Json, Profile, Base, Body;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Json, *DraftPath(Session)) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root)
		|| !Root || !Root->TryGetStringField(TEXT("profile"), Profile) || !Root->TryGetStringField(TEXT("base"), Base)
		|| !Root->TryGetStringField(TEXT("document"), Body) || Profile != Session.ProfileSnapshot || Base != FMD5::HashAnsiString(*Session.OriginalJson))
	{ Result.AddError(TEXT("NKMLOC_AUTHOR_DRAFT"), TEXT("Draft is missing or its profile/base JSON changed. Original draft retained.")); return false; }
	FNKMLocalizationDocument Restored;
	if (!FNKMLocalizationSourceReader::ParseJson(Body, {}, Restored, Result)) { return false; }
	FNKMTextAuthoringSession Candidate = Session;
	Candidate.Document = MoveTemp(Restored);
	if (!Reconcile(Candidate, Result)) { return false; }
	Session = MoveTemp(Candidate);
	return true;
}

bool FNKMTextAuthoring::MakePublishedDocument(const FNKMTextAuthoringSession& Session,
	FNKMLocalizationDocument& Document, FNKMLocalizationResult& Result)
{
	Document = Session.Document;
	auto* Table = Document.Tables.FindByPredicate([&](const auto& T) { return T.Id == Session.Profile.TableId.ToString(); });
	if (!Table) { Result.AddError(TEXT("NKMLOC_AUTHOR_TABLE"), TEXT("Profile table missing.")); return false; }
	for (const auto& Record : Session.Records)
	{
		for (const auto& Field : Session.Profile.Fields)
		{
			FString Key;
			UNKMLocalizationSettings::TryMakeBindingKey(Session.Profile, Record.Id, Field.FieldName, Key);
			const auto* Entry = Table->Entries.FindByPredicate([&](const auto& E) { return E.Key == Key; });
			if (Field.bRequired && (!Entry || Entry->SourceString.TrimStartAndEnd().IsEmpty()))
			{ Result.AddError(TEXT("NKMLOC_AUTHOR_REQUIRED"), TEXT("Required native text missing for ID ") + Record.Id.ToString() + TEXT(", field ") + Field.FieldName.ToString(), Table->Id, Key); }
		}
	}
	TSet<FString> ActiveIds;
	for (const auto& Record : Session.Records) { ActiveIds.Add(Record.Id.ToString()); }
	Table->Entries.RemoveAll([&](const auto& E)
	{
		const auto* Field = Session.Profile.Fields.FindByPredicate([&](const auto& F) { return F.FieldName.ToString() == E.MetaData.FindRef(TEXT("Field")); });
		return E.MetaData.FindRef(TEXT("BindingProfile")) == Session.Profile.ProfileName.ToString()
			&& E.SourceString.TrimStartAndEnd().IsEmpty()
			&& ((Field && !Field->bRequired) || !ActiveIds.Contains(E.MetaData.FindRef(TEXT("RecordId"))));
	});
	return !Result.HasErrors() && FNKMLocalizationValidator::Validate(Document, Result);
}

bool FNKMTextAuthoring::Publish(FNKMTextAuthoringSession& Session, FString& BackupRoot, FNKMLocalizationResult& Result)
{
	return PublishInternal(Session, BackupRoot, Result, [](const FNKMLocalizationDocument& Document,
		TArray<FNKMStringTableDiff>& Diffs, FNKMLocalizationResult& SyncResult)
	{
		return FNKMStringTableSynchronizer::Sync(Document, Diffs, SyncResult);
	});
}

#if WITH_DEV_AUTOMATION_TESTS
bool FNKMTextAuthoring::PublishWithSyncForTesting(FNKMTextAuthoringSession& Session, FString& BackupRoot, FNKMLocalizationResult& Result,
	TFunctionRef<bool(const FNKMLocalizationDocument&, TArray<FNKMStringTableDiff>&, FNKMLocalizationResult&)> Sync)
{
	return PublishInternal(Session, BackupRoot, Result, Sync);
}
#endif

bool FNKMTextAuthoring::PublishInternal(FNKMTextAuthoringSession& Session, FString& BackupRoot, FNKMLocalizationResult& Result,
	TFunctionRef<bool(const FNKMLocalizationDocument&, TArray<FNKMStringTableDiff>&, FNKMLocalizationResult&)> Sync)
{
	BackupRoot.Reset();
	FNKMLocalizationPublishTransaction Publication;
	FString LockError;
	if (!Publication.Begin(LockError)) { Result.AddError(TEXT("NKMLOC-TARGET-LOCK"), LockError); return false; }
	if (FNKMLocalizationOneClickPipelineTask::IsRunning())
	{ Result.AddError(TEXT("NKMLOC-PIPELINE-BUSY"), TEXT("Wait for Build All Localization before publishing authoring text.")); return false; }
	if (Session.bRecoveryRequired)
	{ Result.AddError(TEXT("NKMLOC_AUTHOR_RECOVERY_REQUIRED"), TEXT("Previous rollback was incomplete. Restore the listed backups before reopening/publishing. Draft saving is still available.")); return false; }
	if (!SnapshotValid(Session, Result)) { return false; }
	auto Provider = FNKMLocalizationRecordProviderFactory::Create(Session.Profile, {}, Result);
	TArray<FNKMLocalizationRecord> Current;
	if (!Provider || !Provider->EnumerateRecords(Current, Result)) { return false; }
	TSet<FName> IDs;
	for (const auto& Record : Session.Records) { IDs.Add(Record.Id); }
	if (Current.Num() != IDs.Num() || Current.ContainsByPredicate([&](const auto& R) { return !IDs.Contains(R.Id); }))
	{ Result.AddError(TEXT("NKMLOC_AUTHOR_RECORD_CHANGED"), TEXT("Record IDs changed. Refresh the record list before publishing.")); return false; }
	FNKMLocalizationDocument Published;
	if (!MakePublishedDocument(Session, Published, Result)) { return false; }
	FNKMLocalizationTextIndex Existing;
	if (!FNKMLocalizationTextIndexBuilder::Build(Existing, Result)) { return false; }
	const auto* Table = Published.Tables.FindByPredicate([&](const auto& T) { return T.Id == Session.Profile.TableId.ToString(); });
	const bool bAlreadyOwned = Existing.Documents.ContainsByPredicate([&](const auto& D)
	{ return D.Document.Tables.ContainsByPredicate([&](const auto& T) { return T.AssetPath == Table->AssetPath; }); });
	if (FPackageName::DoesPackageExist(Table->AssetPath) && !bAlreadyOwned)
	{ Result.AddError(TEXT("NKMLOC_AUTHOR_MANUAL_TABLE"), TEXT("Destination is a standalone table. Choose a new table; ownership is not transferred automatically.")); return false; }
	Existing.Documents.RemoveAll([&](const auto& D) { return FPaths::IsSamePath(D.SourcePath, Session.SourcePath); });
	Existing.Documents.Add({Session.SourcePath, Published});
	FNKMLocalizationTextIndex Desired;
	if (!FNKMLocalizationTextIndexBuilder::BuildFromDocuments(Existing.Documents, Desired, Result)) { return false; }
	auto Merged = FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(Desired);
	Merged.Tables.RemoveAll([&](const auto& T) { return T.Id != Session.Profile.TableId.ToString(); });
	TArray<FNKMStringTableDiff> Diffs;
	if (!FNKMStringTableSynchronizer::Preview(Merged, Diffs, Result)) { return false; }
	const FString AssetFilename = FPackageName::LongPackageNameToFilename(Table->AssetPath, FPackageName::GetAssetPackageExtension());
	if (IFileManager::Get().IsReadOnly(*AssetFilename))
	{ Result.AddError(TEXT("NKMLOC_AUTHOR_READ_ONLY"), TEXT("Check out the destination String Table before publishing: ") + AssetFilename); return false; }
	const FString ObjectPath = Table->AssetPath + TEXT(".") + FPackageName::GetLongPackageAssetName(Table->AssetPath);
	UStringTable* ExistingAsset = FindObject<UStringTable>(nullptr, *ObjectPath);
	if (ExistingAsset && ExistingAsset->GetPackage()->IsDirty())
	{ Result.AddError(TEXT("NKMLOC_AUTHOR_UNSAVED_TABLE"), TEXT("Save or revert the destination String Table before publishing.")); return false; }
	if (ExistingAsset && !IFileManager::Get().FileExists(*AssetFilename))
	{ Result.AddError(TEXT("NKMLOC_AUTHOR_UNSAVED_TABLE"), TEXT("Destination exists only in memory; save it before publishing.")); return false; }
	FNKMLocalizationTable OriginalTable;
	TMap<FName, FString> OriginalMetadata;
	if (ExistingAsset)
	{
		OriginalTable.Id = ExistingAsset->GetStringTable()->GetNamespace();
		ExistingAsset->GetStringTable()->EnumerateSourceStrings([&](const FString& Key, const FString& Source)
		{
			auto& Entry = OriginalTable.Entries.Add_GetRef({Key, Source, {}});
			ExistingAsset->GetStringTable()->EnumerateMetaData(Key, [&](FName Name, const FString& Value) { Entry.MetaData.Add(Name, Value); return true; });
			return true;
		});
		if (const auto* Metadata = FMetaData::GetMapForObject(ExistingAsset)) { OriginalMetadata = *Metadata; }
	}
	FNKMLocalizationFileChange Change{Session.SourcePath, Session.OriginalJson, {}};
	if (!FNKMLocalizationSourceWriter::SerializeStructuredJson(Published, Change.Updated, Result)) { return false; }
	TArray<uint8> OriginalSourceBytes;
	if (Session.bSourceExisted && !FFileHelper::LoadFileToArray(OriginalSourceBytes, *Session.SourcePath))
	{ Result.AddError(TEXT("NKMLOC_AUTHOR_BACKUP"), TEXT("Cannot snapshot original JSON bytes; nothing was changed.")); return false; }
	FString AssetBackup;
	if (IFileManager::Get().FileExists(*AssetFilename))
	{
		AssetBackup = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("NKMLocalization/AuthoringAssets")
			/ FGuid::NewGuid().ToString(EGuidFormats::Digits) / FPaths::GetCleanFilename(AssetFilename);
		if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(AssetBackup), true)
			|| IFileManager::Get().Copy(*AssetBackup, *AssetFilename, false, false) != COPY_OK)
		{ Result.AddError(TEXT("NKMLOC_AUTHOR_BACKUP"), TEXT("Cannot back up destination table; no source was changed.")); return false; }
	}
	FString Error;
	if (!Publication.CaptureFile(Session.SourcePath, Error, true) || !Publication.CaptureFile(AssetFilename, Error))
	{ Result.AddError(TEXT("NKMLOC-JOURNAL-BACKUP"), Error); return false; }
	if (!FNKMTextIdentityMigration::Apply({Change}, BackupRoot, Error))
	{ Result.AddError(TEXT("NKMLOC_AUTHOR_SAVE"), Error); return false; }
	if (!Publication.RecordFileWrite(Session.SourcePath, Error)) { Result.AddError(TEXT("NKMLOC-JOURNAL-WRITE"), Error); return false; }
	const FString Journal = BackupRoot / TEXT("Publish.txt");
	const FString Inventory = TEXT("Source: ") + Session.SourcePath + TEXT("\nSource existed: ") + (Session.bSourceExisted ? TEXT("yes") : TEXT("no"))
		+ TEXT("\nAsset: ") + AssetFilename + TEXT("\nAsset backup: ") + AssetBackup + TEXT("\n");
	const bool bRecorded = (!Session.bSourceExisted || FFileHelper::SaveArrayToFile(OriginalSourceBytes, *(BackupRoot / TEXT("Source.original"))))
		&& FFileHelper::SaveStringToFile(Inventory + TEXT("Status: Pending synchronization\n"), *Journal);
	if (!bRecorded) { Result.AddError(TEXT("NKMLOC_AUTHOR_JOURNAL"), TEXT("Cannot record recovery inventory; publication will be rolled back.")); }
	if (!bRecorded || !Sync(Merged, Diffs, Result) || Result.HasErrors())
	{
		UStringTable* ChangedAsset = FindObject<UStringTable>(nullptr, *ObjectPath);
		bool bAssetRestored = true;
		if (ExistingAsset)
		{
			ResetLoaders(ExistingAsset->GetPackage());
			FNKMStringTableSynchronizer::ApplyToAsset(*ExistingAsset, OriginalTable);
			ExistingAsset->GetPackage()->GetMetaData().SetObjectValues(ExistingAsset, OriginalMetadata);
			bAssetRestored = RestoreTextAuthoringFile(AssetFilename, AssetBackup);
			ExistingAsset->GetPackage()->SetDirtyFlag(!bAssetRestored);
			if (bAssetRestored) { FAssetRegistryModule::GetRegistry().ScanModifiedAssetFiles({AssetFilename}); }
		}
		else
		{
			if (ChangedAsset) { ResetLoaders(ChangedAsset->GetPackage()); }
			bAssetRestored = !IFileManager::Get().FileExists(*AssetFilename) || IFileManager::Get().Delete(*AssetFilename, false, false);
			if (ChangedAsset && bAssetRestored)
			{
				UPackage* Package = ChangedAsset->GetPackage();
				FAssetRegistryModule::AssetDeleted(ChangedAsset);
				bAssetRestored = ChangedAsset->Rename(*FGuid::NewGuid().ToString(EGuidFormats::Digits), GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
				ChangedAsset->ClearFlags(RF_Public | RF_Standalone);
				ChangedAsset->SetFlags(RF_Transient);
				Package->SetDirtyFlag(false);
			}
		}
		FString CurrentJson;
		// Do not overwrite a concurrent external edit even when restoring our own failed publication.
		const bool bSourceUnchanged = FFileHelper::LoadFileToString(CurrentJson, *Session.SourcePath) && CurrentJson == Change.Updated;
		const bool bSourceRestored = bSourceUnchanged && (Session.bSourceExisted ? RestoreBytes(Session.SourcePath, OriginalSourceBytes)
			: IFileManager::Get().Delete(*Session.SourcePath, false, false));
		Session.bRecoveryRequired = !bAssetRestored || !bSourceRestored;
		const FString Status = Session.bRecoveryRequired ? TEXT("Recovery required") : TEXT("Rolled back");
		FFileHelper::SaveStringToFile(Inventory + TEXT("Status: ") + Status + TEXT("\n"), *Journal);
		Result.AddError(Session.bRecoveryRequired ? TEXT("NKMLOC_AUTHOR_RECOVERY_REQUIRED") : TEXT("NKMLOC_AUTHOR_ROLLED_BACK"),
			Status + TEXT(". Pending text edits were retained. Source restored: ") + (bSourceRestored ? TEXT("yes") : TEXT("no"))
			+ TEXT("; table restored: ") + (bAssetRestored ? TEXT("yes") : TEXT("no")) + TEXT(". Backups: ") + BackupRoot + TEXT("\nAsset backup: ") + AssetBackup);
		// Finalize the durable journal here, where rollback errors can be reported
		// to the caller instead of repeating a failed rollback in the destructor.
		FString RollbackError;
		if (!Publication.Rollback(RollbackError))
		{ Session.bRecoveryRequired = true; Result.AddError(TEXT("NKMLOC-JOURNAL-RECOVERY"), RollbackError); }
		return false;
	}
	if (!FFileHelper::SaveStringToFile(Inventory + TEXT("Status: Committed\n"), *Journal))
	{ Result.AddWarning(TEXT("NKMLOC_AUTHOR_JOURNAL"), TEXT("Publication succeeded, but the recovery journal could not be marked committed: ") + Journal); }
	if (!AssetBackup.IsEmpty())
	{
		if (!FFileHelper::SaveStringToFile(AssetFilename + TEXT("\nBackup: ") + AssetBackup, *(BackupRoot / TEXT("Assets.txt"))))
		{ Result.AddWarning(TEXT("NKMLOC_AUTHOR_ASSET_BACKUP"), TEXT("Could not write inventory; previous table backup: ") + AssetBackup); }
	}
	Session.OriginalJson = Change.Updated;
	Session.bSourceExisted = true;
	if (!Publication.RecordFileWrite(AssetFilename, Error) || !Publication.Commit(&Error))
	{ Session.bRecoveryRequired = true; Result.AddError(TEXT("NKMLOC-JOURNAL-COMMIT"), Error); return false; }
	return true;
}
