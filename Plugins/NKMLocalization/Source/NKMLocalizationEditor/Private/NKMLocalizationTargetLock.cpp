#include "NKMLocalizationTargetLock.h"

#include "NKMLocalizationJournal.h"
#include "NKMLocalizationSettings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/CriticalSection.h"
#include "HAL/PlatformProcess.h"
#include "Misc/SecureHash.h"
#include "Misc/PackageName.h"
#include "Misc/ConfigCacheIni.h"
#include "UObject/Package.h"

namespace
{
	bool IsProcessAlive(uint32 Pid)
	{
		if (!Pid) { return false; }
		FProcHandle Process = FPlatformProcess::OpenProcess(Pid);
		const bool bAlive = Process.IsValid() && FPlatformProcess::IsProcRunning(Process);
		if (Process.IsValid()) { FPlatformProcess::CloseProc(Process); }
		return bAlive;
	}
	bool RecoverUnderLock(const FString& Root, FString& Error, const bool bRestoreUnknown)
	{
		using namespace NKMLocalizationJournal;
		TArray<FString> Journals;
		IFileManager::Get().FindFilesRecursive(Journals, *Root, TEXT("Journal.json"), true, false);
		struct FPending { FString Path, Started; TSharedPtr<FJsonObject> Json; };
		TArray<FPending> Pending;
		for (const FString& Path : Journals)
		{
			TSharedPtr<FJsonObject> Json;
			FString State, Project, Started, Target;
			double Schema = 0;
			if (!ReadJson(Path, Json) || !Json->TryGetNumberField(TEXT("schemaVersion"), Schema) || Schema != 1
				|| !Json->TryGetStringField(TEXT("state"), State) || !Json->TryGetStringField(TEXT("project"), Project)
				|| !FPaths::IsSamePath(Project, ProjectRoot()) || !Json->TryGetStringField(TEXT("startedAt"), Started)
				|| !Json->TryGetStringField(TEXT("target"), Target) || !Target.Equals(GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName, ESearchCase::IgnoreCase))
			{ Error = TEXT("Invalid publication journal; inspect/restore it before publishing: ") + Path; return false; }
			double RestartPid = 0;
			if (State == TEXT("Recovered") && Json->TryGetNumberField(TEXT("restartPid"), RestartPid)
				&& RestartPid == FPlatformProcess::GetCurrentProcessId())
			{ Error = TEXT("Config files were recovered. Restart the editor before publishing so settings are reloaded: ") + Path; return false; }
			if (State == TEXT("Committed") || State == TEXT("RolledBack") || State == TEXT("Recovered") || State == TEXT("ExternalChangesRetained")) { continue; }
			if (State != TEXT("Pending") && State != TEXT("RecoveryRequired"))
			{ Error = TEXT("Unknown journal state: ") + Path; return false; }
			double Child = 0;
			if (!Json->TryGetNumberField(TEXT("childPid"), Child) || Child < 0 || Child > MAX_uint32 || Child != static_cast<uint32>(Child))
			{ Error = TEXT("Invalid child process identity: ") + Path; return false; }
			if (IsProcessAlive(static_cast<uint32>(Child)))
			{ Error = FString::Printf(TEXT("Interrupted target still has a running child (PID %u). Wait for it to exit before recovery: %s"), static_cast<uint32>(Child), *Path); return false; }
			Pending.Add({Path, Started, Json});
		}
		// Child snapshots unwind before the enclosing publication's original snapshots.
		Pending.Sort([](const FPending& A, const FPending& B) { return A.Started > B.Started; });
		for (auto& Journal : Pending)
		{
			const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
			if (!Journal.Json->TryGetArrayField(TEXT("files"), Entries))
			{ Error = TEXT("Missing file inventory: ") + Journal.Path; return false; }
			struct FRestore { FString Path; TArray<uint8> Before, Current; bool bExisted, bCurrentExists, bUnknown; };
			TArray<FRestore> Restore;
			const FString Directory = FPaths::GetPath(Journal.Path);
			for (const auto& Value : *Entries)
			{
				const auto Entry = Value.IsValid() && Value->Type == EJson::Object ? Value->AsObject() : nullptr;
				FString Path, BeforeBlob, BeforeHash, ExpectedBlob, ExpectedHash;
				bool bExisted = false, bExpectedExists = false;
				if (!Entry.IsValid() || !Entry->TryGetStringField(TEXT("path"), Path) || !IsManagedPath(Path)
					|| !Entry->TryGetBoolField(TEXT("existed"), bExisted) || !Entry->TryGetBoolField(TEXT("expectedExists"), bExpectedExists)
					|| !Entry->TryGetStringField(TEXT("beforeBlob"), BeforeBlob) || !Entry->TryGetStringField(TEXT("beforeHash"), BeforeHash)
					|| !Entry->TryGetStringField(TEXT("expectedBlob"), ExpectedBlob) || !Entry->TryGetStringField(TEXT("expectedHash"), ExpectedHash)
					|| BeforeBlob.IsEmpty() || ExpectedBlob.IsEmpty() || FPaths::GetCleanFilename(BeforeBlob) != BeforeBlob || FPaths::GetCleanFilename(ExpectedBlob) != ExpectedBlob
					|| BeforeBlob.Contains(TEXT("..")) || ExpectedBlob.Contains(TEXT(".."))
					|| !FPaths::IsUnderDirectory(Directory / BeforeBlob, Directory) || !FPaths::IsUnderDirectory(Directory / ExpectedBlob, Directory))
				{ Error = TEXT("Invalid/path-escaping journal entry: ") + Journal.Path; return false; }
				FRestore File; File.Path = Path; File.bExisted = bExisted;
				TArray<uint8> Expected;
				if ((bExisted && (!FFileHelper::LoadFileToArray(File.Before, *(Directory / BeforeBlob)) || Hash(File.Before) != BeforeHash))
					|| (bExpectedExists && (!FFileHelper::LoadFileToArray(Expected, *(Directory / ExpectedBlob)) || Hash(Expected) != ExpectedHash)))
				{ Error = TEXT("Missing/corrupt recovery backup. No publication permitted: ") + Journal.Path; return false; }
				File.bCurrentExists = IFileManager::Get().FileExists(*Path);
				if (File.bCurrentExists && !FFileHelper::LoadFileToArray(File.Current, *Path))
				{ Error = TEXT("Cannot inspect interrupted output: ") + Path; return false; }
				if (File.bCurrentExists == bExisted && File.Current == File.Before) { continue; }
				File.bUnknown = File.bCurrentExists != bExpectedExists || File.Current != Expected;
				if (File.bUnknown && !bRestoreUnknown)
				{ Error = TEXT("External change or unrecorded partial output retained: ") + Path + TEXT(". Original backups: ") + Directory
					+ TEXT(". Restore originals manually, or explicitly run -Mode=Recover -RestoreInterruptedFiles after reviewing backups."); return false; }
				if (FPaths::GetExtension(Path) == TEXT("uasset"))
				{
					FString Package;
					if (!FPackageName::TryConvertFilenameToLongPackageName(Path, Package) || FindPackage(nullptr, *Package))
					{ Error = TEXT("Restart the editor or run headless Recover before restoring a loaded asset: ") + Path; return false; }
				}
				Restore.Add(MoveTemp(File));
			}
			// Validate every entry first. Never overwrite an unknown current file without retaining it.
			bool bConfigRestored = false;
			TArray<FString> RestoredAssets;
			for (const auto& File : Restore)
			{
				if (File.bUnknown && File.bCurrentExists)
				{
					const FString Copy = Directory / TEXT("Conflicts") / FGuid::NewGuid().ToString(EGuidFormats::Digits) / FPaths::GetCleanFilename(File.Path);
					if (!SaveBytes(Copy, File.Current)) { Error = TEXT("Cannot preserve interrupted current file: ") + Copy; return false; }
				}
				// Recheck just before replacement so a newly edited PO is never silently restored.
				TArray<uint8> Current;
				if (IFileManager::Get().FileExists(*File.Path) != File.bCurrentExists
					|| (File.bCurrentExists && (!FFileHelper::LoadFileToArray(Current, *File.Path) || Current != File.Current)))
				{ Error = TEXT("File changed during recovery; retained: ") + File.Path; return false; }
				const bool bOK = File.bExisted ? SaveBytes(File.Path, File.Before) : IFileManager::Get().Delete(*File.Path);
				if (!bOK) { Error = TEXT("Cannot restore interrupted file: ") + File.Path; return false; }
				if (File.Path.EndsWith(TEXT(".ini")) && GConfig) { GConfig->UnloadFile(File.Path); }
				bConfigRestored |= FPaths::IsUnderDirectory(File.Path, FPaths::ConvertRelativePathToFull(FPaths::ProjectConfigDir()));
				if (File.Path.EndsWith(TEXT(".uasset"))) { RestoredAssets.Add(File.Path); }
			}
			if (!RestoredAssets.IsEmpty()) { FAssetRegistryModule::GetRegistry().ScanModifiedAssetFiles(RestoredAssets); }
			Journal.Json->SetStringField(TEXT("state"), TEXT("Recovered"));
			if (bConfigRestored) { Journal.Json->SetNumberField(TEXT("restartPid"), FPlatformProcess::GetCurrentProcessId()); }
			if (!SaveJson(Journal.Path, Journal.Json.ToSharedRef())) { Error = TEXT("Cannot persist recovery completion: ") + Journal.Path; return false; }
			if (bConfigRestored) { Error = TEXT("Config originals recovered. Restart the editor before continuing: ") + Journal.Path; return false; }
		}
		return true;
	}
}

struct FNKMLocalizationTargetLock::FLease
{
	TUniquePtr<FSystemWideCriticalSection> Mutex;
	FString Root;
};

FNKMLocalizationTargetLock::~FNKMLocalizationTargetLock() = default;
void FNKMLocalizationTargetLock::Release() { Lease.Reset(); }
FString FNKMLocalizationTargetLock::GetJournalRoot() const { return Lease ? Lease->Root : FString(); }
bool FNKMLocalizationTargetLock::Acquire(FString& Error, const bool bRecoverInterrupted)
{
	check(IsInGameThread());
	if (Lease) { return true; }
	// Hash the canonical project and target, not user-controlled path segments or PIDs.
	FString Identity = NKMLocalizationJournal::ProjectRoot();
	FPaths::NormalizeDirectoryName(Identity);
#if PLATFORM_WINDOWS
	Identity.ToLowerInline();
#endif
	Identity += TEXT("|") + GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName.ToLower();
	const FString Key = FMD5::HashAnsiString(*Identity);
	static TMap<FString, TWeakPtr<FLease>> Leases;
	if (const auto* Existing = Leases.Find(Key)) { Lease = Existing->Pin(); }
	if (Lease) { return true; }
	auto NewLease = MakeShared<FLease>();
	NewLease->Mutex = MakeUnique<FSystemWideCriticalSection>(TEXT("NKMLOC_") + Key, FTimespan::FromMilliseconds(1));
	NewLease->Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("NKMLocalization/Transactions") / Key;
	if (!NewLease->Mutex->IsValid())
	{ Error = TEXT("Another process owns localization target '") + GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName + TEXT("'. Retry after it finishes. Journal directory: ") + NewLease->Root; return false; }
	if (bRecoverInterrupted && !RecoverUnderLock(NewLease->Root, Error, false)) { return false; }
	Lease = NewLease;
	Leases.Add(Key, Lease);
	return true;
}

bool FNKMLocalizationTargetLock::Recover(FString& Error, const bool bRestoreUnknownFiles)
{
	FNKMLocalizationTargetLock Lock;
	if (!Lock.Acquire(Error, false)) { return false; }
	// Never recover journals belonging to a live nested publication in this process.
	if (Lock.Lease.GetSharedReferenceCount() > 1)
	{ Error = TEXT("A publication is active in this process. Wait before recovery."); return false; }
	return RecoverUnderLock(Lock.Lease->Root, Error, bRestoreUnknownFiles);
}
