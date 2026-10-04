#include "NKMLocalizationPublishTransaction.h"
#include "NKMLocalizationJournal.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "NKMLocalizationSettings.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/ObjectReader.h"
#include "Serialization/ObjectWriter.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"
#include "UObject/PropertyPortFlags.h"

FNKMLocalizationPublishTransaction::~FNKMLocalizationPublishTransaction()
{
	if (!bCommitted)
	{
		FString Error;
		if (!Rollback(Error)) { UE_LOG(LogTemp, Error, TEXT("Localization rollback failed: %s"), *Error); }
	}
}

bool FNKMLocalizationPublishTransaction::Begin(FString& OutError)
{
	if (bCommitted) { OutError = TEXT("Cannot reuse a completed publication."); return false; }
	if (!JournalPath.IsEmpty()) { return true; }
	if (!TargetLock.Acquire(OutError)) { return false; }
	StartedAt = LexToString(FDateTime::UtcNow().GetTicks());
	TargetName = GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName;
	JournalPath = TargetLock.GetJournalRoot() / FGuid::NewGuid().ToString(EGuidFormats::Digits) / TEXT("Journal.json");
	if (!PersistJournal(TEXT("Pending"), OutError)) { JournalPath.Reset(); TargetLock.Release(); return false; }
	return true;
}

bool FNKMLocalizationPublishTransaction::PersistJournal(const FString& State, FString& OutError) const
{
	if (JournalPath.IsEmpty()) { return true; }
	using namespace NKMLocalizationJournal;
	auto Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), 1);
	Root->SetStringField(TEXT("project"), ProjectRoot());
	Root->SetStringField(TEXT("target"), TargetName);
	Root->SetStringField(TEXT("startedAt"), StartedAt);
	Root->SetNumberField(TEXT("ownerPid"), FPlatformProcess::GetCurrentProcessId());
	Root->SetNumberField(TEXT("childPid"), ChildProcessId);
	Root->SetStringField(TEXT("state"), State);
	TArray<TSharedPtr<FJsonValue>> Entries;
	for (const auto& File : Files)
	{
		auto Entry = MakeShared<FJsonObject>();
		Entry->SetStringField(TEXT("path"), File.Path);
		Entry->SetBoolField(TEXT("existed"), File.bExisted);
		Entry->SetBoolField(TEXT("expectedExists"), File.bExpectedExists);
		Entry->SetStringField(TEXT("beforeBlob"), File.BeforeBlob);
		Entry->SetStringField(TEXT("beforeHash"), Hash(File.Bytes));
		Entry->SetStringField(TEXT("expectedBlob"), File.ExpectedBlob);
		Entry->SetStringField(TEXT("expectedHash"), Hash(File.ExpectedBytes));
		Entries.Add(MakeShared<FJsonValueObject>(Entry));
	}
	Root->SetArrayField(TEXT("files"), Entries);
	if (!SaveJson(JournalPath, Root)) { OutError = TEXT("Cannot persist publication journal before writing: ") + JournalPath; return false; }
	return true;
}

bool FNKMLocalizationPublishTransaction::SetChildProcess(const uint32 ProcessId, FString& OutError)
{
	if (!Begin(OutError)) { return false; }
	ChildProcessId = ProcessId;
	return PersistJournal(TEXT("Pending"), OutError);
}

bool FNKMLocalizationPublishTransaction::Commit(FString* OutError)
{
	FString Error;
	if (!PersistJournal(TEXT("Committed"), Error))
	{
		if (OutError) { *OutError = Error; }
		else { UE_LOG(LogTemp, Error, TEXT("%s"), *Error); }
		return false;
	}
	bCommitted = true;
	TargetLock.Release();
	return true;
}

bool FNKMLocalizationPublishTransaction::CaptureFile(const FString& Filename, FString& OutError, const bool bGuardExternalChanges)
{
	const FString Path = FPaths::ConvertRelativePathToFull(Filename);
	if (!NKMLocalizationJournal::IsManagedPath(Path)) { OutError = TEXT("Publication path must remain in project Content/Config/Saved/Plugins: ") + Path; return false; }
	if (!Begin(OutError)) { return false; }
	if (Files.ContainsByPredicate([&Path](const FFileSnapshot& File) { return FPaths::IsSamePath(File.Path, Path); })) { return true; }
	FFileSnapshot File;
	File.Path = Path;
	File.bExisted = IFileManager::Get().FileExists(*Path);
	if (File.bExisted && !FFileHelper::LoadFileToArray(File.Bytes, *Path))
	{
		OutError = TEXT("Cannot back up publication file: ") + Path;
		return false;
	}
	File.bGuardExternalChanges = bGuardExternalChanges;
	File.bExpectedExists = File.bExisted;
	File.ExpectedBytes = File.Bytes;
	File.BeforeBlob = FString::FromInt(Files.Num()) + TEXT(".before");
	File.ExpectedBlob = File.BeforeBlob;
	if (File.bExisted && !NKMLocalizationJournal::SaveBytes(FPaths::GetPath(JournalPath) / File.BeforeBlob, File.Bytes))
	{ OutError = TEXT("Cannot flush original publication backup: ") + Path; return false; }
	Files.Add(MoveTemp(File));
	if (!PersistJournal(TEXT("Pending"), OutError)) { Files.Pop(); return false; }
	return true;
}

bool FNKMLocalizationPublishTransaction::RecordFileWrites(const TArray<FString>& Extensions, FString& OutError)
{
	for (FFileSnapshot& File : Files)
	{
		if (!File.bGuardExternalChanges || !Extensions.ContainsByPredicate([&File](const FString& Extension) { return File.Path.EndsWith(Extension); })) { continue; }
		if (!RecordFileWrite(File.Path, OutError)) { return false; }
	}
	return true;
}

bool FNKMLocalizationPublishTransaction::RecordFileWrite(const FString& Filename, FString& OutError, const TArray<uint8>* WrittenBytes)
{
	const FString Path = FPaths::ConvertRelativePathToFull(Filename);
	FFileSnapshot* File = Files.FindByPredicate([&Path](const auto& Snapshot) { return FPaths::IsSamePath(Snapshot.Path, Path); });
	if (!File) { OutError = TEXT("Published file was not captured: ") + Path; return false; }
	if (WrittenBytes)
	{
		File->bExpectedExists = true;
		File->ExpectedBytes = *WrittenBytes;
		File->bWritten = true;
	}
	else
	{
		File->bExpectedExists = IFileManager::Get().FileExists(*Path);
		File->ExpectedBytes.Reset();
		if (File->bExpectedExists && !FFileHelper::LoadFileToArray(File->ExpectedBytes, *Path))
		{ OutError = TEXT("Cannot read published output: ") + Path; return false; }
	}
	File->bWritten = true;
	File->ExpectedBlob = FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".expected");
	if (File->bExpectedExists && !NKMLocalizationJournal::SaveBytes(FPaths::GetPath(JournalPath) / File->ExpectedBlob, File->ExpectedBytes))
	{ OutError = TEXT("Cannot flush published-state backup: ") + Path; return false; }
	return PersistJournal(TEXT("Pending"), OutError);
}

bool FNKMLocalizationPublishTransaction::ForwardFileWrites(FNKMLocalizationPublishTransaction& Parent, FString& OutError) const
{
	for (const auto& File : Files)
	{
		if (!File.bWritten) { continue; }
		if (auto* Captured = Parent.Files.FindByPredicate([&](const auto& Snapshot) { return FPaths::IsSamePath(Snapshot.Path, File.Path); }))
		{
			// Copy the exact child write, not a possibly newer translator edit.
			const FString ParentPath = Captured->Path;
			if (File.bExpectedExists)
			{ if (!Parent.RecordFileWrite(ParentPath, OutError, &File.ExpectedBytes)) { return false; } }
			else
			{
				Captured->bExpectedExists = false; Captured->ExpectedBytes.Reset(); Captured->bWritten = true;
				Captured->ExpectedBlob = Captured->BeforeBlob;
				if (!Parent.PersistJournal(TEXT("Pending"), OutError)) { return false; }
			}
		}
	}
	return true;
}

bool FNKMLocalizationPublishTransaction::CaptureAsset(UObject* Asset, const bool bNewAsset, FString& OutError)
{
	check(IsInGameThread());
	if (!Asset) { OutError = TEXT("Cannot capture a null publication asset."); return false; }
	if (Assets.ContainsByPredicate([Asset](const FAssetSnapshot& Snapshot) { return Snapshot.Asset.Get() == Asset; })) { return true; }
	const FString Filename = FPackageName::LongPackageNameToFilename(Asset->GetPackage()->GetName(), FPackageName::GetAssetPackageExtension());
	if (!CaptureFile(Filename, OutError)) { return false; }
	FAssetSnapshot Snapshot;
	Snapshot.Asset.Reset(Asset);
	Snapshot.bNew = bNewAsset;
	Snapshot.bDirty = Asset->GetPackage()->IsDirty();
	if (!bNewAsset)
	{
		FObjectWriter Writer(Asset, Snapshot.Bytes, false, false, false, PPF_DuplicateVerbatim);
		if (const TMap<FName, FString>* Metadata = Asset->GetPackage()->GetMetaData().GetMapForObject(Asset)) { Snapshot.Metadata = *Metadata; }
	}
	Assets.Add(MoveTemp(Snapshot));
	return true;
}

bool FNKMLocalizationPublishTransaction::Rollback(FString& OutError)
{
	check(IsInGameThread());
	if (bCommitted) { return true; }
	bool bRestored = true;
	bool bIOFailure = false;
	for (int32 Index = Assets.Num() - 1; Index >= 0; --Index)
	{
		FAssetSnapshot& Snapshot = Assets[Index];
		UObject* Asset = Snapshot.Asset.Get();
		UPackage* Package = Asset->GetPackage();
		if (Snapshot.bNew)
		{
			FAssetRegistryModule::AssetDeleted(Asset);
			Asset->ClearFlags(RF_Public | RF_Standalone);
			Asset->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_AllowPackageLinkerMismatch);
			Asset->MarkAsGarbage();
		}
		else
		{
			FObjectReader Reader(Snapshot.Bytes);
			Reader.SetPortFlags(PPF_DuplicateVerbatim);
			Asset->Serialize(Reader);
			Package->GetMetaData().SetObjectValues(Asset, Snapshot.Metadata);
		}
		Package->SetDirtyFlag(Snapshot.bDirty);
	}
	TArray<FString> RestoredAssets;
	for (const FFileSnapshot& File : Files)
	{
		TArray<uint8> Current;
		const bool bExists = IFileManager::Get().FileExists(*File.Path);
		const bool bRead = !bExists || FFileHelper::LoadFileToArray(Current, *File.Path);
		if (File.bExisted == bExists && bRead && Current == File.Bytes) { continue; }
		if (File.bGuardExternalChanges && (!bRead || bExists != File.bExpectedExists || Current != File.ExpectedBytes))
		{
			// Never replace a translator's concurrent edit. Retain the original for manual recovery.
			const FString Recovery = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("NKMLocalization/Recovery")
				/ FGuid::NewGuid().ToString(EGuidFormats::Digits) / FPaths::GetCleanFilename(File.Path);
			const bool bBackedUp = !File.bExisted || (IFileManager::Get().MakeDirectory(*FPaths::GetPath(Recovery), true) && FFileHelper::SaveArrayToFile(File.Bytes, *Recovery));
			OutError += FString::Printf(TEXT(" External change retained: %s. Original backup: %s%s"), *File.Path,
				File.bExisted ? *Recovery : TEXT("originally absent"), bBackedUp ? TEXT("") : TEXT(" (backup failed)"));
			bRestored = false;
			bIOFailure |= !bBackedUp;
			continue;
		}
		const bool bOK = File.bExisted
			? FFileHelper::SaveArrayToFile(File.Bytes, *File.Path)
			: (!IFileManager::Get().FileExists(*File.Path) || IFileManager::Get().Delete(*File.Path));
		if (!bOK) { bRestored = false; bIOFailure = true; OutError += TEXT(" ") + File.Path; }
		if (bOK && File.bExisted && FPaths::GetExtension(File.Path) == TEXT("uasset")) { RestoredAssets.Add(File.Path); }
	}
	if (!RestoredAssets.IsEmpty()) { FAssetRegistryModule::GetRegistry().ScanModifiedAssetFiles(RestoredAssets); }
	// External edits retained during a completed rollback are not an abandoned run.
	const FString State = bRestored ? TEXT("RolledBack") : bIOFailure ? TEXT("RecoveryRequired") : TEXT("ExternalChangesRetained");
	if (!PersistJournal(State, OutError)) { bRestored = false; }
	bCommitted = true;
	TargetLock.Release();
	return bRestored;
}
