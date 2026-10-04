#include "NKMTableMigration.h"
#include "NKMLocalizationPublishTransaction.h"
#include "NKMLocalizationOneClickPipeline.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Misc/FileHelper.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "NKMLocalizationSourceWriter.h"
#include "NKMLocalizationTextIndex.h"
#include "NKMLocalizationValidator.h"
#include "NKMTextBindingCoverageValidator.h"
#include "NKMStringTableSynchronizer.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Linker.h"
#include "UObject/MetaData.h"

namespace
{
	FString ProfilesText(const TArray<FNKMTextBindingProfile>& Profiles)
	{
		FString Text;
		for (const auto& Profile : Profiles)
		{
			FString Value;
			FNKMTextBindingProfile::StaticStruct()->ExportText(Value, &Profile, nullptr, nullptr, PPF_None, nullptr);
			Text += TEXT("+TextBindingProfiles=") + Value + TEXT("\n");
		}
		return Text;
	}
	FString SettingsText()
	{
		const auto* Settings = GetDefault<UNKMLocalizationSettings>();
		return Settings->LocalizationTargetName + TEXT("\n") + Settings->NativeCulture + TEXT("\n")
			+ Settings->GetNormalizedAuthoringSourceRoot() + TEXT("\n") + Settings->GetNormalizedStringTableAssetRoot()
			+ TEXT("\n") + Settings->GetNormalizedLocalizationTargetRoot() + TEXT("\n") + ProfilesText(Settings->TextBindingProfiles);
	}
	FString Filename(const FNKMTableMigrationPlan& Plan)
	{ return FPackageName::LongPackageNameToFilename(Plan.OriginalTable.AssetPath, FPackageName::GetAssetPackageExtension()); }
	bool RestoreFile(const FString& Path, const FString& Backup)
	{
		const FString Temp = Path + TEXT(".restore-") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const bool bOk = IFileManager::Get().Copy(*Temp, *Backup, false, false) == COPY_OK
			&& IFileManager::Get().Move(*Path, *Temp, true, false);
		IFileManager::Get().Delete(*Temp, false, false); return bOk;
	}
	bool RestoreTexts(const FNKMTableMigrationPlan& Plan, const TArray<bool>& Existed, const FString& Backup)
	{
		bool bOk = true;
		for (int32 I = 0; I < Plan.Files.Num(); ++I)
		{
			const auto& File = Plan.Files[I]; FString Current;
			const bool bExists = FPaths::FileExists(File.Path);
			const bool bReadable = bExists && FFileHelper::LoadFileToString(Current, *File.Path);
			// Never overwrite edits made by another writer during synchronization.
			if (bReadable && Current == File.Original && Existed[I]) { continue; }
			if (!((File.bDelete && !bExists) || (bReadable && Current == File.Updated))) { bOk = false; continue; }
			bOk &= Existed[I] ? RestoreFile(File.Path, Backup / FString::FromInt(I))
				: (!bExists || IFileManager::Get().Delete(*File.Path, false, false));
		}
		return bOk;
	}
	bool Init(const FString& Package, FNKMTableMigrationPlan& Plan, FNKMLocalizationTextIndex& Index, FNKMLocalizationResult& Result)
	{
		Plan = {};
		const auto* Settings = GetDefault<UNKMLocalizationSettings>();
		if (!Package.StartsWith(Settings->GetNormalizedStringTableAssetRoot() + TEXT("/")) || !FPackageName::DoesPackageExist(Package))
		{ Result.AddError(TEXT("NKMLOC_MIGRATION_TABLE"), TEXT("Choose a saved table beneath the configured String Table root.")); return false; }
		auto* Asset = LoadObject<UStringTable>(nullptr, *(Package + TEXT(".") + FPackageName::GetLongPackageAssetName(Package)));
		if (!Asset || Asset->GetPackage()->IsDirty())
		{ Result.AddError(TEXT("NKMLOC_MIGRATION_TABLE"), TEXT("Save/revert the String Table before preview.")); return false; }
		Plan.Asset = Asset;
		Plan.OriginalTable.Id = Asset->GetStringTable()->GetNamespace(); Plan.OriginalTable.AssetPath = Package;
		Asset->GetStringTable()->EnumerateSourceStrings([&](const FString& Key, const FString& Source)
		{
			auto& Entry = Plan.OriginalTable.Entries.Add_GetRef({Key, Source, {}});
			Asset->GetStringTable()->EnumerateMetaData(Key, [&](FName Name, const FString& Value) { Entry.MetaData.Add(Name, Value); return true; }); return true;
		});
		if (const auto* Metadata = FMetaData::GetMapForObject(Asset)) { Plan.OriginalMetadata = *Metadata; }
		Plan.DesiredTable = Plan.OriginalTable;
		Plan.Profiles = Settings->TextBindingProfiles;
		Plan.SettingsSnapshot = SettingsText();
		Plan.AssetDigest = LexToString(FMD5Hash::HashFile(*Filename(Plan)));
		return FNKMLocalizationTextIndexBuilder::Build(Index, Result);
	}
	bool PlanProfiles(FNKMTableMigrationPlan& Plan, FNKMLocalizationResult& Result)
	{
		if (ProfilesText(Plan.Profiles) == ProfilesText(GetDefault<UNKMLocalizationSettings>()->TextBindingProfiles)) { return true; }
		FNKMLocalizationFileChange Change;
		Change.Path = GetDefault<UNKMLocalizationSettings>()->GetDefaultConfigFilename();
		if (!FFileHelper::LoadFileToString(Change.Original, *Change.Path))
		{ Result.AddError(TEXT("NKMLOC_MIGRATION_CONFIG"), TEXT("Cannot read profile configuration.")); return false; }
		const FString Section = TEXT("[/Script/NKMLocalization.NKMLocalizationSettings]");
		const FString NewProfiles = TEXT("!TextBindingProfiles=ClearArray\n") + ProfilesText(Plan.Profiles);
		TArray<FString> Lines; Change.Original.ParseIntoArrayLines(Lines, false);
		bool bInSection = false, bFoundSection = false;
		for (const auto& Line : Lines)
		{
			const FString Trimmed = Line.TrimStartAndEnd();
			if (Trimmed.StartsWith(TEXT("["))) { bInSection = Trimmed == Section; }
			if (bInSection && Trimmed == Section)
			{ Change.Updated += Line + TEXT("\n") + NewProfiles; bFoundSection = true; continue; }
			FString Key, Value;
			if (bInSection && Trimmed.Split(TEXT("="), &Key, &Value))
			{
				Key.TrimStartAndEndInline();
				if (Key.StartsWith(TEXT("+")) || Key.StartsWith(TEXT("-")) || Key.StartsWith(TEXT("!")) || Key.StartsWith(TEXT("."))) { Key.RightChopInline(1); }
				if (Key == TEXT("TextBindingProfiles"))
				{
					// Config arrays produced by UE use complete, single-line struct values.
					if (Value.TrimStartAndEnd().EndsWith(TEXT("\\")))
					{ Result.AddError(TEXT("NKMLOC_MIGRATION_CONFIG"), TEXT("Multiline profile config requires normalization before migration.")); return false; }
					continue;
				}
			}
			Change.Updated += Line + TEXT("\n");
		}
		if (!bFoundSection) { Change.Updated += TEXT("\n") + Section + TEXT("\n") + NewProfiles; }
		if (Change.Original.Contains(TEXT("\r\n"))) { Change.Updated.ReplaceInline(TEXT("\n"), TEXT("\r\n")); }
		Plan.Files.Add(MoveTemp(Change)); return true;
	}
	bool PlanSource(const FNKMLocalizationIndexedDocument& Source, const FNKMLocalizationTable* Replacement,
		const FString& TableId, FNKMTableMigrationPlan& Plan, FNKMLocalizationResult& Result)
	{
		FNKMLocalizationFileChange Change; Change.Path = Source.SourcePath;
		TSharedPtr<FJsonObject> Root;
		const TArray<TSharedPtr<FJsonValue>>* Tables = nullptr;
		if (FPaths::GetExtension(Change.Path) != TEXT("json") || !FFileHelper::LoadFileToString(Change.Original, *Change.Path)
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Change.Original), Root) || !Root
			|| !Root->HasField(TEXT("schemaVersion")) || !Root->TryGetArrayField(TEXT("tables"), Tables))
		{ Result.AddError(TEXT("NKMLOC_MIGRATION_SOURCE"), TEXT("Ownership/key migration requires structured source JSON: ") + Change.Path); return false; }
		TArray<TSharedPtr<FJsonValue>> Updated = *Tables;
		const int32 Index = Updated.IndexOfByPredicate([&](const auto& Value)
		{ FString Id; return Value->AsObject() && Value->AsObject()->TryGetStringField(TEXT("id"), Id) && Id == TableId; });
		if (Index == INDEX_NONE) { Result.AddError(TEXT("NKMLOC_MIGRATION_SOURCE"), TEXT("Source table changed; preview again.")); return false; }
		if (Replacement)
		{
			FNKMLocalizationDocument Document = Source.Document; Document.Tables = {*Replacement};
			FString Json; TSharedPtr<FJsonObject> ReplacementRoot;
			if (!FNKMLocalizationSourceWriter::SerializeStructuredJson(Document, Json, Result)
				|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), ReplacementRoot)) { return false; }
			// Keep unrelated tables and root fields verbatim in the parsed tree.
			auto RawTable = Updated[Index]->AsObject();
			RawTable->SetArrayField(TEXT("entries"), ReplacementRoot->GetArrayField(TEXT("tables"))[0]->AsObject()->GetArrayField(TEXT("entries")));
		}
		else { Updated.RemoveAt(Index); }
		Change.bDelete = Updated.IsEmpty();
		Root->SetArrayField(TEXT("tables"), Updated);
		FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Change.Updated));
		Plan.Files.Add(MoveTemp(Change)); return true;
	}
	void Finish(FNKMTableMigrationPlan& Plan, const FString& Operation)
	{
		Plan.Summary = Operation + TEXT("\nTable: ") + Plan.OriginalTable.AssetPath
			+ FString::Printf(TEXT("\n%d entries → %d entries; %d source/config/translation files.\n"), Plan.OriginalTable.Entries.Num(), Plan.DesiredTable.Entries.Num(), Plan.Files.Num());
		for (const auto& File : Plan.Files) { Plan.Summary += (File.bDelete ? TEXT("BACK UP + REMOVE: ") : TEXT("WRITE: ")) + File.Path + TEXT("\n"); }
		Plan.Summary += TEXT("Existing asset path and legacy keys stay intact. Run Build All after applying.\n");
		Plan.bReady = true;
	}
}

bool FNKMTableMigration::PlanOwnership(const FString& Package, bool bGenerated, const FString& SourceRelative,
	FNKMTableMigrationPlan& Plan, FNKMLocalizationResult& Result)
{
	FNKMLocalizationTextIndex Index;
	if (!Init(Package, Plan, Index, Result)) { return false; }
	TArray<FNKMLocalizationIndexedDocument> Owners;
	for (const auto& Source : Index.Documents)
	{ if (Source.Document.Tables.ContainsByPredicate([&](const auto& Table) { return Table.AssetPath == Package; })) { Owners.Add(Source); } }
	if (bGenerated)
	{
		if (!Owners.IsEmpty()) { Result.AddError(TEXT("NKMLOC_MIGRATION_OWNER"), TEXT("This table is already JSON-owned.")); return false; }
		const auto* Settings = GetDefault<UNKMLocalizationSettings>();
		const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Settings->GetNormalizedAuthoringSourceRoot());
		const FString Path = FPaths::ConvertRelativePathToFull(Root, SourceRelative);
		if (SourceRelative.IsEmpty() || !FPaths::IsUnderDirectory(Path, Root)
			|| !FPaths::IsUnderDirectory(Path, FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()))
			|| FPaths::GetExtension(Path) != TEXT("json") || FPaths::FileExists(Path))
		{ Result.AddError(TEXT("NKMLOC_MIGRATION_PATH"), TEXT("Choose a new relative .json filename beneath Authoring Source Root.")); return false; }
		FNKMLocalizationDocument Document; Document.Target = Settings->LocalizationTargetName; Document.NativeCulture = Settings->NativeCulture;
		Document.Tables = {Plan.DesiredTable};
		FNKMLocalizationFileChange Change{Path, {}, {}};
		Change.bMustBeMissing = true;
		if (!FNKMLocalizationValidator::Validate(Document, Result) || !FNKMLocalizationSourceWriter::SerializeStructuredJson(Document, Change.Updated, Result)) { return false; }
		Plan.Files.Add(MoveTemp(Change));
		FString Relative = Path; FPaths::MakePathRelativeTo(Relative, *FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()));
		Plan.DesiredTable.OwnerSourceFiles = {Relative};
		FString ProfileRelative = Path; FPaths::MakePathRelativeTo(ProfileRelative, *(Root + TEXT("/")));
		for (auto& Profile : Plan.Profiles)
		{
			if (Profile.TableId.ToString() != Plan.OriginalTable.Id) { continue; }
			if (!Profile.AuthoringSourceFile.IsEmpty())
			{ Result.AddError(TEXT("NKMLOC_MIGRATION_PROFILE"), TEXT("Profile already refers to another authoring source. Restore or correct it before adoption.")); return false; }
			Profile.AuthoringSourceFile = ProfileRelative; Profile.bAllowUnpublishedSource = false;
			auto Provider = FNKMLocalizationRecordProviderFactory::Create(Profile, {}, Result);
			FNKMTextBindingCoverageReport Coverage;
			if (!Provider || !FNKMTextBindingCoverageValidator::Validate(Profile, *Provider, Document, Coverage, Result)) { return false; }
		}
	}
	else
	{
		if (Owners.IsEmpty()) { Result.AddError(TEXT("NKMLOC_MIGRATION_OWNER"), TEXT("This table is already standalone.")); return false; }
		const auto Merged = FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(Index);
		const auto* Table = Merged.Tables.FindByPredicate([&](const auto& T) { return T.AssetPath == Package; });
		const auto Diff = FNKMStringTableSynchronizer::BuildDiff(Plan.Asset.Get(), *Table);
		if (Diff.HasChanges()) { Result.AddError(TEXT("NKMLOC_MIGRATION_UNSYNCED"), TEXT("Synchronize source JSON and save the table before releasing ownership.")); return false; }
		for (const auto& Owner : Owners) { if (!PlanSource(Owner, nullptr, Plan.OriginalTable.Id, Plan, Result)) { return false; } }
		Plan.DesiredTable.bStandalone = true;
		for (auto& Profile : Plan.Profiles)
		{ if (Profile.TableId.ToString() == Plan.OriginalTable.Id) { Profile.AuthoringSourceFile.Reset(); Profile.bAllowUnpublishedSource = false; } }
	}
	if (!PlanProfiles(Plan, Result)) { return false; }
	Finish(Plan, bGenerated ? TEXT("Standalone → JSON-owned (identities unchanged)") : TEXT("JSON-owned → standalone (identities unchanged)")); return true;
}

bool FNKMTableMigration::PlanKeys(FName ProfileName, const FString& KeyPattern, bool bEncodeIds,
	FNKMTableMigrationPlan& Plan, FNKMLocalizationResult& Result)
{
	const auto* Settings = GetDefault<UNKMLocalizationSettings>();
	const auto* Profile = Settings->FindTextBindingProfile(ProfileName);
	FName RuntimeId;
	if (!Profile || Profile->AuthoringSourceFile.IsEmpty() || Profile->Fields.IsEmpty())
	{ Result.AddError(TEXT("NKMLOC_MIGRATION_PROFILE"), TEXT("Choose a published JSON-backed Binding Profile.")); return false; }
	if (!KeyPattern.Contains(TEXT("{Id}")) || !KeyPattern.Contains(TEXT("{Field}")))
	{ Result.AddError(TEXT("NKMLOC_MIGRATION_PATTERN"), TEXT("Key pattern must include {Id} and {Field}.")); return false; }
	Settings->TryResolveOverride(Profile->TableId, RuntimeId);
	const FString Package = RuntimeId.IsNone() ? Settings->MakeConventionalTablePackagePath(Profile->TableId) : FPackageName::ObjectPathToPackageName(RuntimeId.ToString());
	FNKMLocalizationTextIndex Index;
	if (!Init(Package, Plan, Index, Result)) { return false; }
	auto* DesiredProfile = Plan.Profiles.FindByPredicate([&](const auto& P) { return P.ProfileName == ProfileName; });
	DesiredProfile->KeyPattern = KeyPattern; DesiredProfile->bEncodeRecordIds = bEncodeIds;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Settings->GetNormalizedAuthoringSourceRoot() / Profile->AuthoringSourceFile);
	const auto* Source = Index.Documents.FindByPredicate([&](const auto& D) { return FPaths::IsSamePath(D.SourcePath, Path); });
	if (!Source) { Result.AddError(TEXT("NKMLOC_MIGRATION_SOURCE"), TEXT("Restore the profile source before migration.")); return false; }
	const auto* SourceTable = Source->Document.Tables.FindByPredicate([&](const auto& T) { return T.AssetPath == Package; });
	if (!SourceTable) { Result.AddError(TEXT("NKMLOC_MIGRATION_SOURCE"), TEXT("Profile source does not own the selected table.")); return false; }
	const auto CurrentMerged = FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(Index);
	const auto* CurrentTable = CurrentMerged.Tables.FindByPredicate([&](const auto& T) { return T.AssetPath == Package; });
	if (!CurrentTable || FNKMStringTableSynchronizer::BuildDiff(Plan.Asset.Get(), *CurrentTable).HasChanges())
	{ Result.AddError(TEXT("NKMLOC_MIGRATION_UNSYNCED"), TEXT("Synchronize the table with its source before changing keys.")); return false; }
	FNKMLocalizationTable Updated = *SourceTable;
	TArray<FNKMTextIdentityRedirect> Redirects;
	TArray<FNKMLocalizationEntry> Additions;
	for (auto& Entry : Updated.Entries)
	{
		if (Entry.MetaData.FindRef(TEXT("BindingProfile")) != ProfileName.ToString()) { continue; }
		FString OldKey, NewKey;
		const FName Id(*Entry.MetaData.FindRef(TEXT("RecordId"))), Field(*Entry.MetaData.FindRef(TEXT("Field")));
		if (Id.IsNone() || Field.IsNone() || !Profile->Fields.ContainsByPredicate([&](const auto& F) { return F.FieldName == Field; })
			|| !UNKMLocalizationSettings::TryMakeBindingKey(*Profile, Id, Field, OldKey) || OldKey != Entry.Key
			|| !UNKMLocalizationSettings::TryMakeBindingKey(*DesiredProfile, Id, Field, NewKey) || !FNKMLocalizationValidator::IsValidTextKey(NewKey))
		{ Result.AddError(TEXT("NKMLOC_MIGRATION_KEY"), TEXT("Invalid binding metadata or new key."), Updated.Id, Entry.Key); return false; }
		if (NewKey == Entry.Key) { continue; }
		if (Index.Entries.ContainsByPredicate([&](const auto& E) { return E.Namespace == Updated.Id && E.Key.Equals(NewKey, ESearchCase::IgnoreCase); })
			|| Additions.ContainsByPredicate([&](const auto& E) { return E.Key.Equals(NewKey, ESearchCase::IgnoreCase); }))
		{ Result.AddError(TEXT("NKMLOC_MIGRATION_COLLISION"), TEXT("Destination identity already exists; no files changed."), Updated.Id, NewKey); return false; }
		auto Copy = Entry; Copy.Key = NewKey; Additions.Add(MoveTemp(Copy));
		Redirects.Add({Updated.Id, Entry.Key, Updated.Id, NewKey, Entry.SourceString});
		Entry.MetaData.Remove(TEXT("BindingProfile")); Entry.MetaData.Remove(TEXT("RecordId")); Entry.MetaData.Remove(TEXT("Field"));
		Entry.MetaData.Add(TEXT("LegacyKeyFor"), NewKey);
	}
	Updated.Entries.Append(Additions);
	if (Redirects.IsEmpty()) { Result.AddError(TEXT("NKMLOC_MIGRATION_NO_CHANGE"), TEXT("No bound keys would change.")); return false; }
	if (!PlanSource(*Source, &Updated, Updated.Id, Plan, Result)) { return false; }
	auto Documents = Index.Documents;
	for (auto& D : Documents) { if (FPaths::IsSamePath(D.SourcePath, Path)) { *D.Document.Tables.FindByPredicate([&](const auto& T) { return T.AssetPath == Package; }) = Updated; } }
	FNKMLocalizationTextIndex DesiredIndex;
	if (!FNKMLocalizationTextIndexBuilder::BuildFromDocuments(Documents, DesiredIndex, Result)) { return false; }
	const auto Merged = FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(DesiredIndex);
	Plan.DesiredTable = *Merged.Tables.FindByPredicate([&](const auto& T) { return T.AssetPath == Package; });
	FString Error;
	if (!FNKMTextIdentityMigration::Plan(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Settings->GetNormalizedLocalizationTargetRoot()), Redirects, Plan.Files, Error))
	{ Result.AddError(TEXT("NKMLOC_MIGRATION_TRANSLATION"), Error); return false; }
	if (!PlanProfiles(Plan, Result)) { return false; }
	Finish(Plan, TEXT("Binding key migration (legacy keys retained)"));
	for (const auto& Redirect : Redirects) { Plan.Summary += Redirect.FromKey + TEXT(" → ") + Redirect.ToKey + TEXT("\n"); }
	return true;
}

bool FNKMTableMigration::Apply(FNKMTableMigrationPlan& Plan, FString& BackupRoot, FNKMLocalizationResult& Result)
{
	return ApplyInternal(Plan, BackupRoot, Result, [](const auto& Document, auto& R)
	{ TArray<FNKMStringTableDiff> Diffs; return FNKMStringTableSynchronizer::Sync(Document, Diffs, R); });
}
#if WITH_DEV_AUTOMATION_TESTS
bool FNKMTableMigration::ApplyWithSyncForTesting(FNKMTableMigrationPlan& Plan, FString& BackupRoot, FNKMLocalizationResult& Result,
	TFunctionRef<bool(const FNKMLocalizationDocument&, FNKMLocalizationResult&)> Sync)
{ return ApplyInternal(Plan, BackupRoot, Result, Sync); }
#endif

bool FNKMTableMigration::ApplyInternal(FNKMTableMigrationPlan& Plan, FString& BackupRoot, FNKMLocalizationResult& Result,
	TFunctionRef<bool(const FNKMLocalizationDocument&, FNKMLocalizationResult&)> Sync)
{
	FNKMLocalizationPublishTransaction Publication;
	FString LockError;
	if (!Publication.Begin(LockError)) { Result.AddError(TEXT("NKMLOC-TARGET-LOCK"), LockError); return false; }
	if (FNKMLocalizationOneClickPipelineTask::IsRunning())
	{ Result.AddError(TEXT("NKMLOC-PIPELINE-BUSY"), TEXT("Wait for Build All Localization before migrating tables.")); return false; }
	BackupRoot.Reset(); auto* Asset = Plan.Asset.Get();
	if (!Plan.bReady || !Asset || Asset->GetPackage()->IsDirty() || SettingsText() != Plan.SettingsSnapshot
		|| FNKMStringTableSynchronizer::BuildDiff(Asset, Plan.OriginalTable).HasChanges()
		|| LexToString(FMD5Hash::HashFile(*Filename(Plan))) != Plan.AssetDigest || IFileManager::Get().IsReadOnly(*Filename(Plan)))
	{ Result.AddError(TEXT("NKMLOC_MIGRATION_STALE"), TEXT("Preview is stale or the table is dirty/read-only. Save/check out and preview again.")); return false; }
	// Resolve aliases and schema again before any write. Ownership changes are explicit here only.
	FNKMLocalizationDocument Document; Document.Target = GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName;
	Document.NativeCulture = GetDefault<UNKMLocalizationSettings>()->NativeCulture; Document.Tables = {Plan.DesiredTable};
	if (!FNKMLocalizationValidator::Validate(Document, Result)) { return false; }
	BackupRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("NKMLocalization/TableMigrations") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	if (!IFileManager::Get().MakeDirectory(*BackupRoot, true) || IFileManager::Get().Copy(*(BackupRoot / TEXT("Table.uasset")), *Filename(Plan), false, false) != COPY_OK)
	{ Result.AddError(TEXT("NKMLOC_MIGRATION_BACKUP"), TEXT("Cannot back up table; nothing changed.")); return false; }
	TArray<bool> Existed;
	FString Inventory = Plan.Summary + TEXT("\nTable backup: Table.uasset\n");
	for (int32 I = 0; I < Plan.Files.Num(); ++I)
	{
		const bool bExists = FPaths::FileExists(Plan.Files[I].Path); Existed.Add(bExists);
		FString Current;
		if ((Plan.Files[I].bMustBeMissing && bExists) || (bExists && (!FFileHelper::LoadFileToString(Current, *Plan.Files[I].Path)
			|| Current != Plan.Files[I].Original || IFileManager::Get().IsReadOnly(*Plan.Files[I].Path))) || (!bExists && !Plan.Files[I].Original.IsEmpty()))
		{ Result.AddError(TEXT("NKMLOC_MIGRATION_STALE"), TEXT("A source/config/translation file changed after preview: ") + Plan.Files[I].Path); return false; }
		Inventory += FString::Printf(TEXT("%d [%s]: %s\n"), I, bExists ? TEXT("existing") : TEXT("new"), *Plan.Files[I].Path);
		if (bExists && IFileManager::Get().Copy(*(BackupRoot / FString::FromInt(I)), *Plan.Files[I].Path, false, false) != COPY_OK)
		{ Result.AddError(TEXT("NKMLOC_MIGRATION_BACKUP"), TEXT("Cannot snapshot migration files; nothing changed.")); return false; }
	}
	if (!FFileHelper::SaveStringToFile(Inventory + TEXT("\nStatus: Pending\n"), *(BackupRoot / TEXT("Migration.txt"))))
	{ Result.AddError(TEXT("NKMLOC_MIGRATION_BACKUP"), TEXT("Cannot write recovery inventory.")); return false; }
	FString TextBackup, Error;
	if (!Publication.CaptureAsset(Asset, false, Error)) { Result.AddError(TEXT("NKMLOC-JOURNAL-BACKUP"), Error); return false; }
	for (const auto& File : Plan.Files)
	{ if (!Publication.CaptureFile(File.Path, Error, true)) { Result.AddError(TEXT("NKMLOC-JOURNAL-BACKUP"), Error); return false; } }
	if (!FNKMTextIdentityMigration::Apply(Plan.Files, TextBackup, Error))
	{
		Plan.bReady = false;
		const bool bRestored = RestoreTexts(Plan, Existed, BackupRoot);
		if (!bRestored) { Asset->GetPackage()->SetDirtyFlag(true); }
		FFileHelper::SaveStringToFile(Inventory + (bRestored ? TEXT("\nStatus: Rolled back\n") : TEXT("\nStatus: Recovery required\n")), *(BackupRoot / TEXT("Migration.txt")));
		FString RollbackError;
		if (!Publication.Rollback(RollbackError)) { Result.AddError(TEXT("NKMLOC-JOURNAL-RECOVERY"), RollbackError); }
		Asset->GetPackage()->SetDirtyFlag(!bRestored || !RollbackError.IsEmpty());
		Result.AddError(bRestored ? TEXT("NKMLOC_MIGRATION_WRITE") : TEXT("NKMLOC_MIGRATION_RECOVERY_REQUIRED"), Error + TEXT("\nBackups: ") + BackupRoot); return false;
	}
	for (const auto& File : Plan.Files)
	{ if (!Publication.RecordFileWrite(File.Path, Error)) { Result.AddError(TEXT("NKMLOC-JOURNAL-WRITE"), Error); return false; } }
	Plan.bReady = false;
	auto& Metadata = Asset->GetPackage()->GetMetaData();
	Metadata.RemoveValue(Asset, TEXT("NKM.Localization.SourceFiles")); Metadata.RemoveValue(Asset, TEXT("NKM.Localization.Standalone"));
	if (!Sync(Document, Result) || Result.HasErrors())
	{
		ResetLoaders(Asset->GetPackage()); FNKMStringTableSynchronizer::ApplyToAsset(*Asset, Plan.OriginalTable);
		Metadata.SetObjectValues(Asset, Plan.OriginalMetadata);
		bool bRestored = RestoreFile(Filename(Plan), BackupRoot / TEXT("Table.uasset"));
		Asset->GetPackage()->SetDirtyFlag(!bRestored);
		bRestored &= RestoreTexts(Plan, Existed, BackupRoot);
		Asset->GetPackage()->SetDirtyFlag(!bRestored);
		FFileHelper::SaveStringToFile(Inventory + (bRestored ? TEXT("\nStatus: Rolled back\n") : TEXT("\nStatus: Recovery required\n")), *(BackupRoot / TEXT("Migration.txt")));
		FAssetRegistryModule::GetRegistry().ScanModifiedAssetFiles({Filename(Plan)});
		FString RollbackError;
		if (!Publication.Rollback(RollbackError)) { Result.AddError(TEXT("NKMLOC-JOURNAL-RECOVERY"), RollbackError); }
		Asset->GetPackage()->SetDirtyFlag(!bRestored || !RollbackError.IsEmpty());
		Result.AddError(bRestored ? TEXT("NKMLOC_MIGRATION_ROLLED_BACK") : TEXT("NKMLOC_MIGRATION_RECOVERY_REQUIRED"), TEXT("Migration failed. Backups: ") + BackupRoot); return false;
	}
	GetMutableDefault<UNKMLocalizationSettings>()->TextBindingProfiles = Plan.Profiles;
	// Keep ReloadConfig/dashboard refresh from reading the pre-migration cached array.
	// Test plans redirect the config file into Saved and must not alter the real Game cache.
	if (GConfig && Plan.Files.ContainsByPredicate([](const auto& File)
		{ return FPaths::IsSamePath(File.Path, GetDefault<UNKMLocalizationSettings>()->GetDefaultConfigFilename()); }))
	{
		TArray<FString> Values;
		for (const auto& Profile : Plan.Profiles)
		{
			FString Value; FNKMTextBindingProfile::StaticStruct()->ExportText(Value, &Profile, nullptr, nullptr, PPF_None, nullptr);
			Values.Add(MoveTemp(Value));
		}
		GConfig->SetArray(TEXT("/Script/NKMLocalization.NKMLocalizationSettings"), TEXT("TextBindingProfiles"), Values, GGameIni);
	}
	if (!FFileHelper::SaveStringToFile(Inventory + TEXT("\nStatus: Committed\n"), *(BackupRoot / TEXT("Migration.txt"))))
	{ Result.AddWarning(TEXT("NKMLOC_MIGRATION_JOURNAL"), TEXT("Migration committed but journal update failed: ") + BackupRoot); }
	if (!Publication.Commit(&Error)) { Result.AddError(TEXT("NKMLOC-JOURNAL-COMMIT"), Error); return false; }
	return true;
}
