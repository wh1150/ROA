#include "NKMLocalizationPipelineRunner.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformFileManager.h"
#include "Hash/Blake3.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationTextIndex.h"
#include "NKMLocalizationPublishTransaction.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/UnrealType.h"

namespace
{
	constexpr int32 LedgerSchemaVersion = 1;
	constexpr int32 ReportSchemaVersion = 1;

	FString GetTargetName()
	{
		return GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName;
	}

	FString GetArtifactName(const FString& Extension)
	{
		return GetTargetName() + Extension;
	}

	FString GetConfigRelativePath(const FString& Stage)
	{
		return FString::Printf(TEXT("Config/Localization/%s_%s.ini"), *GetTargetName(), *Stage);
	}

	FString ProjectPath(const FString& RelativePath)
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), RelativePath);
	}

	FString GetLedgerPath()
	{
		return ProjectPath(FString::Printf(TEXT("Content/Ter/Localization/State/%sPoLedger.json"), *GetTargetName()));
	}

	FString GetTargetPath(const FString& RelativePath)
	{
		return ProjectPath(GetDefault<UNKMLocalizationSettings>()->GetNormalizedLocalizationTargetRoot() / RelativePath);
	}

	bool HashFile(const FString& Path, FString& OutHash)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			return false;
		}

		OutHash = LexToString(FBlake3::HashBuffer(Bytes.GetData(), Bytes.Num()));
		return true;
	}

	bool BuildPOSnapshot(TMap<FString, FString>& OutSnapshot, FNKMLocalizationResult& Result)
	{
		for (const FString& Culture : FNKMLocalizationPipelineRunner::GetCultures())
		{
			const FString RelativePath = Culture / GetArtifactName(TEXT(".po"));
			const FString AbsolutePath = GetTargetPath(RelativePath);
			if (!FPaths::FileExists(AbsolutePath))
			{
				continue;
			}

			FString Hash;
			if (!HashFile(AbsolutePath, Hash))
			{
				Result.AddError(TEXT("NKMLOC-PO-READ"), FString::Printf(TEXT("Failed to read PO file '%s'."), *AbsolutePath));
				return false;
			}

			OutSnapshot.Add(RelativePath, MoveTemp(Hash));
		}

		return true;
	}

	bool LoadLedger(TMap<FString, FString>& OutSnapshot, FNKMLocalizationResult& Result)
	{
		FString Json;
		const FString LedgerPath = GetLedgerPath();
		if (!FFileHelper::LoadFileToString(Json, *LedgerPath))
		{
			Result.AddError(TEXT("NKMLOC-PO-LEDGER-READ"), FString::Printf(TEXT("Failed to read PO ledger '%s'."), *LedgerPath));
			return false;
		}

		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			Result.AddError(TEXT("NKMLOC-PO-LEDGER-JSON"), FString::Printf(TEXT("PO ledger '%s' is not valid JSON."), *LedgerPath));
			return false;
		}

		double SchemaVersion = 0.0;
		FString Target;
		if (!Root->TryGetNumberField(TEXT("schemaVersion"), SchemaVersion)
			|| static_cast<int32>(SchemaVersion) != LedgerSchemaVersion
			|| !Root->TryGetStringField(TEXT("target"), Target)
			|| Target != GetTargetName()
			|| !Root->HasTypedField<EJson::Object>(TEXT("files")))
		{
			Result.AddError(TEXT("NKMLOC-PO-LEDGER-SCHEMA"), FString::Printf(TEXT("PO ledger '%s' has an unsupported schema or target."), *LedgerPath));
			return false;
		}

		const TSharedPtr<FJsonObject> Files = Root->GetObjectField(TEXT("files"));
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Files->Values)
		{
			FString Hash;
			if (!Pair.Value.IsValid() || !Pair.Value->TryGetString(Hash))
			{
				Result.AddError(TEXT("NKMLOC-PO-LEDGER-SCHEMA"), FString::Printf(TEXT("PO ledger entry '%s' is not a hash string."), *Pair.Key));
				return false;
			}
			OutSnapshot.Add(Pair.Key, MoveTemp(Hash));
		}

		return true;
	}

	bool SaveJsonAtomically(const FString& Path, const FString& Json)
	{
		const FString Directory = FPaths::GetPath(Path);
		if (!IFileManager::Get().MakeDirectory(*Directory, true))
		{
			return false;
		}

		const FString TemporaryPath = Path + TEXT(".tmp");
		if (!FFileHelper::SaveStringToFile(Json, *TemporaryPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			return false;
		}

		if (!IFileManager::Get().Move(*Path, *TemporaryPath, true, true, false, true))
		{
			IFileManager::Get().Delete(*TemporaryPath, false, true);
			return false;
		}

		return true;
	}

	bool IsNonEmptyFile(const FString& Path)
	{
		return FPaths::FileExists(Path) && IFileManager::Get().FileSize(*Path) > 0;
	}

	bool ReadTargetConfig(
		const FString& ConfigRelativePath,
		FString& OutNativeCulture,
		TArray<FString>& OutCultures,
		FNKMLocalizationResult& Result)
	{
		const FString ConfigPath = FConfigCacheIni::NormalizeConfigIniPath(ProjectPath(ConfigRelativePath));
		if (!FPaths::FileExists(ConfigPath)
			|| !GConfig->GetString(TEXT("CommonSettings"), TEXT("NativeCulture"), OutNativeCulture, ConfigPath)
			|| GConfig->GetArray(TEXT("CommonSettings"), TEXT("CulturesToGenerate"), OutCultures, ConfigPath) == 0)
		{
			Result.AddError(TEXT("NKMLOC-CONFIG-SCHEMA"), FString::Printf(TEXT("Localization config has no NativeCulture or CulturesToGenerate: '%s'."), *ConfigPath));
			return false;
		}
		return true;
	}

	bool ValidateTargetConfigs(FNKMLocalizationResult& Result)
	{
		const TArray<FString> Configs = {
			GetConfigRelativePath(TEXT("Gather")),
			GetConfigRelativePath(TEXT("Export")),
			GetConfigRelativePath(TEXT("Import")),
			GetConfigRelativePath(TEXT("Compile"))};

		FString ExpectedNativeCulture;
		TArray<FString> ExpectedCultures;
		if (!ReadTargetConfig(Configs[0], ExpectedNativeCulture, ExpectedCultures, Result))
		{
			return false;
		}

		const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
		TSet<FString> UniqueCultures;
		for (const FString& Culture : ExpectedCultures)
		{
			UniqueCultures.Add(Culture);
		}
		if (ExpectedNativeCulture != Settings->NativeCulture
			|| ExpectedCultures != Settings->SupportedCultures
			|| UniqueCultures.Num() != ExpectedCultures.Num())
		{
			Result.AddError(TEXT("NKMLOC-CULTURE-CONFIG"), FString::Printf(TEXT("%s cultures differ from Project Settings > NKM Localization."), *GetTargetName()));
			return false;
		}

		for (int32 ConfigIndex = 1; ConfigIndex < Configs.Num(); ++ConfigIndex)
		{
			FString NativeCulture;
			TArray<FString> Cultures;
			if (!ReadTargetConfig(Configs[ConfigIndex], NativeCulture, Cultures, Result))
			{
				return false;
			}
			if (NativeCulture != ExpectedNativeCulture || Cultures != ExpectedCultures)
			{
				Result.AddError(
					TEXT("NKMLOC-CULTURE-CONFIG-DRIFT"),
					FString::Printf(TEXT("NativeCulture/CulturesToGenerate differs from %s_Gather.ini: '%s'."), *GetTargetName(), *ProjectPath(Configs[ConfigIndex])));
				return false;
			}
		}

		const FString ExpectedTargetRoot = GetDefault<UNKMLocalizationSettings>()->GetNormalizedLocalizationTargetRoot();
		for (const FString& Config : Configs)
		{
			const FString ConfigPath = FConfigCacheIni::NormalizeConfigIniPath(ProjectPath(Config));
			FString SourcePath;
			FString DestinationPath;
			if (!GConfig->GetString(TEXT("CommonSettings"), TEXT("SourcePath"), SourcePath, ConfigPath)
				|| !GConfig->GetString(TEXT("CommonSettings"), TEXT("DestinationPath"), DestinationPath, ConfigPath)
				|| SourcePath != ExpectedTargetRoot
				|| DestinationPath != ExpectedTargetRoot)
			{
				Result.AddError(
					TEXT("NKMLOC-TARGET-PATH-DRIFT"),
					FString::Printf(TEXT("Localization target paths differ from NKM Localization settings: '%s'."), *ConfigPath));
				return false;
			}
		}

		return true;
	}

	bool VerifyArtifact(const FString& RelativePath, FNKMLocalizationResult& Result)
	{
		const FString AbsolutePath = GetTargetPath(RelativePath);
		if (!IsNonEmptyFile(AbsolutePath))
		{
			Result.AddError(TEXT("NKMLOC-ARTIFACT-MISSING"), FString::Printf(TEXT("Required localization artifact is missing or empty: '%s'."), *AbsolutePath));
			return false;
		}
		return true;
	}

	bool JsonObjectContainsFieldRecursive(const TSharedPtr<FJsonObject>& Object, const FString& FieldName)
	{
		if (!Object.IsValid())
		{
			return false;
		}

		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Object->Values)
		{
			if (Pair.Key == FieldName)
			{
				return true;
			}
			if (!Pair.Value.IsValid())
			{
				continue;
			}

			if (Pair.Value->Type == EJson::Object && JsonObjectContainsFieldRecursive(Pair.Value->AsObject(), FieldName))
			{
				return true;
			}
			if (Pair.Value->Type == EJson::Array)
			{
				for (const TSharedPtr<FJsonValue>& ArrayValue : Pair.Value->AsArray())
				{
					if (ArrayValue.IsValid()
						&& ArrayValue->Type == EJson::Object
						&& JsonObjectContainsFieldRecursive(ArrayValue->AsObject(), FieldName))
					{
						return true;
					}
				}
			}
		}

		return false;
	}

	bool VerifyManifestContainsEntries(FNKMLocalizationResult& Result)
	{
		const FString ManifestPath = GetTargetPath(GetArtifactName(TEXT(".manifest")));
		FString Json;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Json, *ManifestPath))
		{
			Result.AddError(
				TEXT("NKMLOC-MANIFEST-EMPTY"),
				FString::Printf(TEXT("%s manifest has no gathered text entries: '%s'."), *GetTargetName(), *ManifestPath));
			return false;
		}

		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		if (!FJsonSerializer::Deserialize(Reader, Root)
			|| !JsonObjectContainsFieldRecursive(Root, TEXT("Keys")))
		{
			Result.AddError(
				TEXT("NKMLOC-MANIFEST-EMPTY"),
				FString::Printf(TEXT("%s manifest has no gathered text entries: '%s'."), *GetTargetName(), *ManifestPath));
			return false;
		}
		return true;
	}

	bool VerifyGatherArtifacts(FNKMLocalizationResult& Result, const TArray<FString>* CultureSubset = nullptr)
	{
		bool bValid = VerifyArtifact(GetArtifactName(TEXT(".manifest")), Result);
		bValid = VerifyManifestContainsEntries(Result) && bValid;
		for (const FString& Culture : CultureSubset ? *CultureSubset : FNKMLocalizationPipelineRunner::GetCultures())
		{
			bValid = VerifyArtifact(Culture / GetArtifactName(TEXT(".archive")), Result) && bValid;
			bValid = VerifyArtifact(Culture / GetArtifactName(TEXT(".po")), Result) && bValid;
		}
		return bValid;
	}

	bool VerifyCompiledArtifacts(FNKMLocalizationResult& Result, const TArray<FString>* CultureSubset = nullptr)
	{
		bool bValid = VerifyGatherArtifacts(Result, CultureSubset);
		bValid = VerifyArtifact(GetArtifactName(TEXT(".locmeta")), Result) && bValid;
		for (const FString& Culture : CultureSubset ? *CultureSubset : FNKMLocalizationPipelineRunner::GetCultures())
		{
			bValid = VerifyArtifact(Culture / GetArtifactName(TEXT(".locres")), Result) && bValid;
		}
		return bValid;
	}

	bool VerifyNoGatherConflicts(FNKMLocalizationResult& Result)
	{
		const FString ConflictPath = GetTargetPath(GetArtifactName(TEXT("_Conflicts.txt")));
		const int64 Size = IFileManager::Get().FileSize(*ConflictPath);
		if (Size > 0)
		{
			Result.AddError(TEXT("NKMLOC-GATHER-CONFLICT"), FString::Printf(TEXT("Gather conflict report is not empty: '%s'."), *ConflictPath));
			return false;
		}
		if (Size == -1)
		{
			Result.AddError(TEXT("NKMLOC-GATHER-CONFLICT-REPORT"), FString::Printf(TEXT("Gather did not produce conflict report '%s'."), *ConflictPath));
			return false;
		}
		return true;
	}

}

void FNKMLocalizationPOLedger::FindChangedFiles(
	const TMap<FString, FString>& Expected,
	const TMap<FString, FString>& Current,
	TArray<FString>& OutChangedFiles)
{
	TSet<FString> AllFiles;
	for (const TPair<FString, FString>& Pair : Expected)
	{
		AllFiles.Add(Pair.Key);
	}
	for (const TPair<FString, FString>& Pair : Current)
	{
		AllFiles.Add(Pair.Key);
	}

	for (const FString& File : AllFiles)
	{
		const FString* ExpectedHash = Expected.Find(File);
		const FString* CurrentHash = Current.Find(File);
		if (!ExpectedHash || !CurrentHash || *ExpectedHash != *CurrentHash)
		{
			OutChangedFiles.Add(File);
		}
	}
	OutChangedFiles.Sort();
}

bool FNKMLocalizationPOLedger::CheckCurrentState(FNKMLocalizationResult& Result)
{
	TMap<FString, FString> Current;
	if (!BuildPOSnapshot(Current, Result))
	{
		return false;
	}

	if (Current.IsEmpty())
	{
		return true;
	}

	if (!FPaths::FileExists(GetLedgerPath()))
	{
		Result.AddError(
			TEXT("NKMLOC-PO-LEDGER-MISSING"),
			TEXT("PO files exist without an import/export ledger. Run ImportCompile first, or use -ForcePOOverwrite only when discarding those PO edits is intentional."));
		return false;
	}

	TMap<FString, FString> Expected;
	if (!LoadLedger(Expected, Result))
	{
		return false;
	}

	TArray<FString> ChangedFiles;
	FindChangedFiles(Expected, Current, ChangedFiles);
	if (!ChangedFiles.IsEmpty())
	{
		Result.AddError(
			TEXT("NKMLOC-PO-UNIMPORTED"),
			FString::Printf(
				TEXT("PO files changed since the last successful ImportCompile or GatherExport: %s. Run ImportCompile before exporting, or use -ForcePOOverwrite only to discard edits."),
				*FString::Join(ChangedFiles, TEXT(", "))));
		return false;
	}

	return true;
}

bool FNKMLocalizationPOLedger::Update(FNKMLocalizationResult& Result)
{
	TMap<FString, FString> Snapshot;
	if (!BuildPOSnapshot(Snapshot, Result))
	{
		return false;
	}

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), LedgerSchemaVersion);
	Root->SetStringField(TEXT("target"), GetTargetName());
	Root->SetStringField(TEXT("hashAlgorithm"), TEXT("BLAKE3-256"));
	Root->SetStringField(TEXT("updatedAtUtc"), FDateTime::UtcNow().ToIso8601());

	TSharedRef<FJsonObject> Files = MakeShared<FJsonObject>();
	TArray<FString> Paths;
	Snapshot.GetKeys(Paths);
	Paths.Sort();
	for (const FString& Path : Paths)
	{
		Files->SetStringField(Path, Snapshot.FindChecked(Path));
	}
	Root->SetObjectField(TEXT("files"), Files);

	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	if (!FJsonSerializer::Serialize(Root, Writer) || !SaveJsonAtomically(GetLedgerPath(), Json))
	{
		Result.AddError(TEXT("NKMLOC-PO-LEDGER-WRITE"), FString::Printf(TEXT("Failed to write PO ledger '%s'."), *GetLedgerPath()));
		return false;
	}

	return true;
}

struct FNKMLocalizationPipelineTask::FImpl
{
	FNKMLocalizationResult Result;
	FNKMLocalizationPipelineReport Report;
	FNKMLocalizationPublishTransaction Publication;
	TArray<FString> Stages;
	int32 StageIndex = 0;
	bool bFinished = false;
	FProcHandle Process;
	void* ReadPipe = nullptr;
	void* WritePipe = nullptr;
	double StartedAt = 0;
	FString Output;
	FString LastLine;
	FString ExportRoot;
	FString ReadyPath;
	FString ConfigurationSignature;
	TArray<FString> Cultures;
	TArray<FString> ConfigPaths;
	TMap<FString, FString> InputPOs;
	bool bConfigurationChanged = false;

	~FImpl()
	{
		if (Process.IsValid())
		{
			FPlatformProcess::TerminateProc(Process, true);
			FPlatformProcess::WaitForProc(Process);
			FPlatformProcess::CloseProc(Process);
		}
		FPlatformProcess::ClosePipe(ReadPipe, WritePipe);
		if (!ReadyPath.IsEmpty()) { IFileManager::Get().Delete(*ReadyPath); }
		for (const FString& Path : ConfigPaths) { IFileManager::Get().Delete(*Path); }
	}
	void Finish(const bool bSuccess)
	{
		bFinished = true;
		Report.bSucceeded = bSuccess && !Result.HasErrors();
		Report.FinishedAtUtc = FDateTime::UtcNow().ToIso8601();
		if (Report.bSucceeded)
		{
			FString Error;
			if (!Publication.Commit(&Error))
			{ Report.bSucceeded = false; Result.AddError(TEXT("NKMLOC-JOURNAL-COMMIT"), Error); }
		}
		if (!Report.bSucceeded)
		{
			FString Error;
			if (!Publication.Rollback(Error)) { Result.AddError(TEXT("NKMLOC-STAGE-ROLLBACK"), Error); }
		}
	}
	void DrainOutput()
	{
		const FString Chunk = FPlatformProcess::ReadPipe(ReadPipe);
		Output += Chunk;
		TArray<FString> Lines;
		Chunk.ParseIntoArrayLines(Lines);
		if (!Lines.IsEmpty()) { LastLine = Lines.Last().Left(240); }
	}
	bool PublishExport()
	{
		for (const FString& Culture : Cultures)
		{
			const FString Relative = Culture / GetArtifactName(TEXT(".po"));
			const FString Path = GetTargetPath(Relative);
			const FString* ExpectedHash = InputPOs.Find(Relative);
			TArray<uint8> Exported;
			if (!FFileHelper::LoadFileToArray(Exported, *(ExportRoot / Relative)) || Exported.IsEmpty())
			{ Result.AddError(TEXT("NKMLOC-EXPORT-MISSING"), TEXT("Staged PO is missing: ") + ExportRoot / Relative); return false; }
			if (IFileManager::Get().FileExists(*Path) != (ExpectedHash != nullptr))
			{ Result.AddError(TEXT("NKMLOC-PO-CONCURRENT-EDIT"), TEXT("PO existence changed before publication: ") + Path); return false; }
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
			// Append opens without truncating; the same read/write handle locks out other writers.
			TUniquePtr<IFileHandle> Handle(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Path, true, true));
			if (!Handle || Handle->Size() > MAX_int32)
			{ Result.AddError(TEXT("NKMLOC-PO-PUBLISH-LOCK"), TEXT("Cannot lock PO for checked publication. Check permissions/open translators: ") + Path); return false; }
			TArray<uint8> Current;
			Current.SetNumUninitialized(static_cast<int32>(Handle->Size()));
			if (!Handle->Seek(0) || (!Current.IsEmpty() && !Handle->Read(Current.GetData(), Current.Num()))
				|| (ExpectedHash ? LexToString(FBlake3::HashBuffer(Current.GetData(), Current.Num())) != *ExpectedHash : !Current.IsEmpty()))
			{ Result.AddError(TEXT("NKMLOC-PO-CONCURRENT-EDIT"), TEXT("PO changed before publication; external edit retained: ") + Path); return false; }
			const bool bWritten = Handle->Seek(0) && Handle->Write(Exported.GetData(), Exported.Num())
				&& Handle->Truncate(Exported.Num()) && Handle->Flush(true);
			Handle.Reset();
			FString Error;
			if (!Publication.RecordFileWrite(Path, Error, bWritten ? &Exported : nullptr)) { Result.AddError(TEXT("NKMLOC-PO-PUBLISH-RECORD"), Error); return false; }
			if (!bWritten) { Result.AddError(TEXT("NKMLOC-PO-PUBLISH-WRITE"), TEXT("Cannot publish PO: ") + Path); return false; }
		}
		return true;
	}
};

FNKMLocalizationPipelineTask::FNKMLocalizationPipelineTask(const FString& Mode, const bool bForcePOOverwrite, const TArray<FString>& CultureSubset)
	: Impl(MakeUnique<FImpl>())
{
	Impl->ConfigurationSignature = FNKMLocalizationPipelineRunner::GetConfigurationSignature();
	Impl->Cultures = CultureSubset.IsEmpty() ? FNKMLocalizationPipelineRunner::GetCultures() : CultureSubset;
	Impl->Report.Mode = Mode;
	Impl->Report.StartedAtUtc = FDateTime::UtcNow().ToIso8601();
	FString LockError;
	if (!Impl->Publication.Begin(LockError)) { Impl->Result.AddError(TEXT("NKMLOC-TARGET-LOCK"), LockError); Impl->Finish(false); return; }
	if (!ValidateTargetConfigs(Impl->Result)) { Impl->Finish(false); return; }
	if (Mode.Equals(TEXT("Verify"), ESearchCase::IgnoreCase))
	{
		Impl->Finish(VerifyNoGatherConflicts(Impl->Result) && VerifyCompiledArtifacts(Impl->Result) && FNKMLocalizationPOLedger::CheckCurrentState(Impl->Result));
		return;
	}
	if (Mode.Equals(TEXT("GatherExport"), ESearchCase::IgnoreCase)) { Impl->Stages = {TEXT("Gather"), TEXT("Export")}; }
	else if (Mode.Equals(TEXT("ImportCompile"), ESearchCase::IgnoreCase)) { Impl->Stages = {TEXT("Import"), TEXT("Compile")}; }
	else if (Mode.Equals(TEXT("Gather"), ESearchCase::IgnoreCase)) { Impl->Stages = {TEXT("Gather")}; }
	else if (Mode.Equals(TEXT("Export"), ESearchCase::IgnoreCase)) { Impl->Stages = {TEXT("Export")}; }
	else if (Mode.Equals(TEXT("Import"), ESearchCase::IgnoreCase)) { Impl->Stages = {TEXT("Import")}; }
	else if (Mode.Equals(TEXT("Compile"), ESearchCase::IgnoreCase)) { Impl->Stages = {TEXT("Compile")}; }
	else { Impl->Result.AddError(TEXT("NKMLOC-MODE"), TEXT("Unsupported pipeline mode: ") + Mode); Impl->Finish(false); return; }
	if (Impl->Stages.Contains(TEXT("Gather")))
	{
		if (!bForcePOOverwrite && !FNKMLocalizationPOLedger::CheckCurrentState(Impl->Result)) { Impl->Finish(false); return; }
		if (bForcePOOverwrite) { Impl->Result.AddWarning(TEXT("NKMLOC-PO-FORCE-OVERWRITE"), TEXT("PO overwrite protection was explicitly bypassed.")); }
	}
	if (Impl->Stages.Contains(TEXT("Import")) || Impl->Stages.Contains(TEXT("Compile")))
	{
		FNKMLocalizationTextIndex Index;
		if (!VerifyGatherArtifacts(Impl->Result, &Impl->Cultures) || !FNKMLocalizationTextIndexBuilder::Build(Index, Impl->Result)
			|| !FNKMLocalizationTextIndexBuilder::ValidateTranslations(Index, Impl->Result)) { Impl->Finish(false); return; }
	}
	if (!FNKMLocalizationPipelineRunner::CaptureArtifacts(Impl->Publication, Impl->Result, true)
		|| !BuildPOSnapshot(Impl->InputPOs, Impl->Result)) { Impl->Finish(false); return; }
	// A child reads immutable stage configs, never a concurrently edited project INI.
	const FString RunRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("NKMLocalization/StageConfigs") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	IFileManager::Get().MakeDirectory(*RunRoot, true);
	for (const FString& Stage : Impl->Stages)
	{
		FConfigFile Config;
		Config.Read(ProjectPath(GetConfigRelativePath(Stage)));
		Config.SetArray(TEXT("CommonSettings"), TEXT("CulturesToGenerate"), Impl->Cultures);
		if (Stage == TEXT("Export"))
		{
			Impl->ExportRoot = RunRoot / TEXT("ExportedPOs");
			Config.SetString(TEXT("CommonSettings"), TEXT("DestinationPath"), *Impl->ExportRoot);
			for (const FString& Culture : Impl->Cultures)
			{
				const FString Relative = Culture / GetArtifactName(TEXT(".po"));
				const FString Source = GetTargetPath(Relative);
				if (!FPaths::FileExists(Source)) { continue; }
				const FString Copy = Impl->ExportRoot / Relative;
				if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Copy), true) || IFileManager::Get().Copy(*Copy, *Source, false, false) != COPY_OK)
				{ Impl->Result.AddError(TEXT("NKMLOC-EXPORT-STAGING"), TEXT("Cannot stage existing PO comments: ") + Source); Impl->Finish(false); return; }
			}
		}
		const FString Path = RunRoot / (Stage + TEXT(".ini"));
		Impl->ConfigPaths.Add(Path);
		if (!Config.Write(Path)) { Impl->Result.AddError(TEXT("NKMLOC-STAGE-CONFIG"), TEXT("Cannot save immutable stage config: ") + Path); Impl->Finish(false); return; }
	}
}

FNKMLocalizationPipelineTask::~FNKMLocalizationPipelineTask() = default;
bool FNKMLocalizationPipelineTask::IsFinished() const { return Impl->bFinished; }
const FNKMLocalizationResult& FNKMLocalizationPipelineTask::GetResult() const { return Impl->Result; }
const FNKMLocalizationPipelineReport& FNKMLocalizationPipelineTask::GetReport() const { return Impl->Report; }
bool FNKMLocalizationPipelineTask::ForwardFileWrites(FNKMLocalizationPublishTransaction& Parent, FString& Error) const { return Impl->Publication.ForwardFileWrites(Parent, Error); }
FString FNKMLocalizationPipelineTask::GetLiveStatus() const
{
	return Impl->Process.IsValid()
		? FString::Printf(TEXT("%s: %.0fs | %s"), *Impl->Stages[Impl->StageIndex], FPlatformTime::Seconds() - Impl->StartedAt, *Impl->LastLine)
		: FString();
}

void FNKMLocalizationPipelineTask::Advance()
{
	check(IsInGameThread());
	if (Impl->bFinished) { return; }
	Impl->bConfigurationChanged |= !Impl->ConfigurationSignature.Equals(FNKMLocalizationPipelineRunner::GetConfigurationSignature(), ESearchCase::CaseSensitive);
	if (Impl->bConfigurationChanged && !Impl->Process.IsValid())
	{ Impl->Result.AddError(TEXT("NKMLOC-CONFIG-CHANGED"), TEXT("Localization settings changed during the run. Outputs were rolled back; run again with the new settings.")); Impl->Finish(false); return; }
	if (!Impl->Process.IsValid())
	{
		const FString Name = Impl->Stages[Impl->StageIndex];
		TMap<FString, FString> Current;
		TArray<FString> Changed;
		if (!BuildPOSnapshot(Current, Impl->Result)) { Impl->Finish(false); return; }
		FNKMLocalizationPOLedger::FindChangedFiles(Impl->InputPOs, Current, Changed);
		if (!Changed.IsEmpty()) { Impl->Result.AddError(TEXT("NKMLOC-PO-CONCURRENT-EDIT"), TEXT("PO files changed during the pipeline; external edits were retained. Run again.")); Impl->Finish(false); return; }
		const FString ConfigPath = Impl->ConfigPaths[Impl->StageIndex];
		FNKMLocalizationStageReport& Stage = Impl->Report.Stages.AddDefaulted_GetRef();
		Stage.Name = Name;
		Stage.ConfigPath = GetConfigRelativePath(Name);
		Stage.ExitCode = 1;
		Impl->StartedAt = FPlatformTime::Seconds();
		Impl->Output.Reset();
		Impl->LastLine.Reset();
		FString DDCArguments;
		FString DDCGraph;
		if (FParse::Value(FCommandLine::Get(), TEXT("DDC="), DDCGraph, false) && !DDCGraph.IsEmpty()) { DDCArguments = FString::Printf(TEXT(" -DDC=\"%s\""), *DDCGraph); }
		else if (FParse::Param(FCommandLine::Get(), TEXT("DDC-ForceMemoryCache"))) { DDCArguments = TEXT(" -DDC-ForceMemoryCache"); }
		const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
		Impl->ReadyPath = FPaths::GetPath(ConfigPath) / (Token + TEXT(".ready"));
		const FString Params = FString::Printf(
			TEXT("\"%s\" -run=NKMLocalization -Mode=StageWorker -Config=\"%s\" -ReadyFile=\"%s\" -Token=%s -OwnerPID=%u -DisableSCCSubmit -unattended -NoCrashDialog -nop4 -NullRHI -nosound -stdout -FullStdOutLogOutput%s"),
			*FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath()), *ConfigPath, *Impl->ReadyPath, *Token, FPlatformProcess::GetCurrentProcessId(), *DDCArguments);
		uint32 ChildPid = 0;
		if (FPaths::FileExists(ConfigPath) && FPlatformProcess::CreatePipe(Impl->ReadPipe, Impl->WritePipe))
		{
			Impl->Process = FPlatformProcess::CreateProc(FPlatformProcess::ExecutablePath(), *Params, false, true, true,
				&ChildPid, 0, nullptr, Impl->WritePipe, nullptr, Impl->WritePipe);
		}
		if (!Impl->Process.IsValid())
		{
			Impl->Result.AddError(TEXT("NKMLOC-STAGE-LAUNCH-FAILED"), TEXT("Could not start localization commandlet: ") + ConfigPath);
			Impl->Finish(false);
		}
		else
		{
			FString Error;
			// The child cannot touch outputs until its PID is durable in the parent journal.
			if (!Impl->Publication.SetChildProcess(ChildPid, Error) || !FFileHelper::SaveStringToFile(Token, *Impl->ReadyPath))
			{
				FPlatformProcess::TerminateProc(Impl->Process, true); FPlatformProcess::WaitForProc(Impl->Process);
				FPlatformProcess::CloseProc(Impl->Process); Impl->Process.Reset();
				Impl->Result.AddError(TEXT("NKMLOC-CHILD-JOURNAL"), Error + TEXT(" Cannot authorize stage worker.")); Impl->Finish(false);
			}
		}
		return;
	}
	Impl->DrainOutput();
	const double Elapsed = FPlatformTime::Seconds() - Impl->StartedAt;
	if (FPlatformProcess::IsProcRunning(Impl->Process))
	{
		if (Elapsed < 1800.0) { return; }
		FPlatformProcess::TerminateProc(Impl->Process, true);
		FPlatformProcess::WaitForProc(Impl->Process);
		Impl->Result.AddError(TEXT("NKMLOC-STAGE-TIMEOUT"), TEXT("Localization commandlet exceeded 30 minutes."));
	}
	Impl->DrainOutput();
	FNKMLocalizationStageReport& Stage = Impl->Report.Stages.Last();
	FPlatformProcess::GetProcReturnCode(Impl->Process, &Stage.ExitCode);
	Stage.DurationSeconds = Elapsed;
	FPlatformProcess::CloseProc(Impl->Process);
	Impl->Process.Reset();
	FString ChildError;
	if (!Impl->Publication.SetChildProcess(0, ChildError)) { Impl->Result.AddError(TEXT("NKMLOC-CHILD-JOURNAL"), ChildError); }
	IFileManager::Get().Delete(*Impl->ReadyPath); Impl->ReadyPath.Reset();
	FPlatformProcess::ClosePipe(Impl->ReadPipe, Impl->WritePipe);
	Impl->ReadPipe = Impl->WritePipe = nullptr;
	if (Stage.Name != TEXT("Export")) { FNKMLocalizationPipelineRunner::RecordArtifactWrites(Impl->Publication, Stage.Name, Impl->Result); }
	if (Impl->bConfigurationChanged)
	{ Impl->Result.AddError(TEXT("NKMLOC-CONFIG-CHANGED"), TEXT("Localization settings changed while a commandlet was running. Outputs were rolled back.")); Impl->Finish(false); return; }
	TMap<FString, FString> CurrentPOs;
	TArray<FString> ChangedPOs;
	BuildPOSnapshot(CurrentPOs, Impl->Result);
	{
		FNKMLocalizationPOLedger::FindChangedFiles(Impl->InputPOs, CurrentPOs, ChangedPOs);
		if (!ChangedPOs.IsEmpty()) { Impl->Result.AddError(TEXT("NKMLOC-PO-CONCURRENT-EDIT"), TEXT("PO input changed during a commandlet. Publication was not accepted; external edits were retained.")); }
	}
	Impl->InputPOs = MoveTemp(CurrentPOs);
	const FString StageLogPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("NKMLocalization/Logs") / (FPaths::GetBaseFilename(Stage.ConfigPath) + TEXT(".log"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(StageLogPath), true);
	FFileHelper::SaveStringToFile(Impl->Output, *StageLogPath);
	if (Stage.ExitCode != 0) { Impl->Result.AddError(TEXT("NKMLOC-STAGE-FAILED"), FString::Printf(TEXT("Localization stage '%s' exited with code %d. Log: %s"), *Stage.Name, Stage.ExitCode, *StageLogPath)); }
	bool bValid = !Impl->Result.HasErrors();
	if (bValid && Stage.Name == TEXT("Gather")) { bValid = VerifyNoGatherConflicts(Impl->Result); }
	if (bValid && Stage.Name == TEXT("Export"))
	{
		bValid = Impl->PublishExport() && VerifyGatherArtifacts(Impl->Result, &Impl->Cultures) && FNKMLocalizationPOLedger::Update(Impl->Result);
		Impl->InputPOs.Reset();
		bValid = BuildPOSnapshot(Impl->InputPOs, Impl->Result) && bValid;
	}
	if (bValid && Stage.Name == TEXT("Compile")) { bValid = VerifyCompiledArtifacts(Impl->Result, &Impl->Cultures) && FNKMLocalizationPOLedger::Update(Impl->Result); }
	bValid = FNKMLocalizationPipelineRunner::RecordArtifactWrites(Impl->Publication, Stage.Name, Impl->Result) && bValid;
	++Impl->StageIndex;
	if (!bValid || Impl->StageIndex == Impl->Stages.Num()) { Impl->Finish(bValid); }
}

bool FNKMLocalizationPipelineRunner::CaptureArtifacts(FNKMLocalizationPublishTransaction& Publication, FNKMLocalizationResult& Result, const bool bGuardExternalChanges)
{
	TArray<FString> Files = {GetLedgerPath(), GetLedgerPath() + TEXT(".tmp")};
	for (const FString& Extension : {TEXT(".manifest"), TEXT(".locmeta"), TEXT(".csv"), TEXT("_Conflicts.txt")}) { Files.Add(GetTargetPath(GetArtifactName(Extension))); }
	for (const FString& Culture : GetCultures())
	{
		for (const FString& Extension : {TEXT(".archive"), TEXT(".po"), TEXT(".locres")}) { Files.Add(GetTargetPath(Culture / GetArtifactName(Extension))); }
	}
	FString Error;
	for (const FString& File : Files)
	{
		if (!Publication.CaptureFile(File, Error, bGuardExternalChanges)) { Result.AddError(TEXT("NKMLOC-STAGE-BACKUP"), Error); return false; }
	}
	return true;
}

bool FNKMLocalizationPipelineRunner::RecordArtifactWrites(FNKMLocalizationPublishTransaction& Publication, const FString& Stage, FNKMLocalizationResult& Result)
{
	TArray<FString> Extensions;
	if (Stage == TEXT("Gather")) { Extensions = {TEXT(".manifest"), TEXT(".archive"), TEXT(".csv"), TEXT("_Conflicts.txt")}; }
	else if (Stage == TEXT("Import")) { Extensions = {TEXT(".archive")}; }
	else if (Stage == TEXT("Export")) { Extensions = {TEXT("PoLedger.json"), TEXT("PoLedger.json.tmp")}; }
	else if (Stage == TEXT("Compile")) { Extensions = {TEXT(".locres"), TEXT(".locmeta"), TEXT("PoLedger.json"), TEXT("PoLedger.json.tmp")}; }
	FString Error;
	if (!Publication.RecordFileWrites(Extensions, Error)) { Result.AddError(TEXT("NKMLOC-STAGE-OUTPUT-READ"), Error); return false; }
	return true;
}

FString FNKMLocalizationPipelineRunner::GetConfigurationSignature()
{
	const auto* Settings = GetDefault<UNKMLocalizationSettings>();
	FString Signature;
	for (TFieldIterator<FProperty> It(Settings->GetClass()); It; ++It)
	{
		if (!It->HasAnyPropertyFlags(CPF_Config) || It->GetName().StartsWith(TEXT("Applied"))) { continue; }
		FString Value;
		It->ExportText_InContainer(0, Value, Settings, Settings, const_cast<UNKMLocalizationSettings*>(Settings), PPF_None);
		Signature += It->GetName() + TEXT("=") + Value + TEXT("\n");
	}
	return Signature;
}

bool FNKMLocalizationPipelineRunner::GetExistingCultures(TArray<FString>& ExistingCultures, FNKMLocalizationResult& Result)
{
	ExistingCultures.Reset();
	TMap<FString, FString> Known;
	if (FPaths::FileExists(GetLedgerPath()) && !LoadLedger(Known, Result)) { return false; }
	const bool bManifest = FPaths::FileExists(GetTargetPath(GetArtifactName(TEXT(".manifest"))));
	for (const FString& Culture : GetCultures())
	{
		const bool bArchive = FPaths::FileExists(GetTargetPath(Culture / GetArtifactName(TEXT(".archive"))));
		const bool bPO = FPaths::FileExists(GetTargetPath(Culture / GetArtifactName(TEXT(".po"))));
		const bool bPreviouslyPublished = Known.Contains(Culture / GetArtifactName(TEXT(".po")))
			|| FPaths::FileExists(GetTargetPath(Culture / GetArtifactName(TEXT(".locres"))));
		if ((bArchive || bPO || bPreviouslyPublished) && (!bManifest || !bArchive || !bPO))
		{ Result.AddError(TEXT("NKMLOC-ONECLICK-PARTIAL-ARTIFACTS"), TEXT("Restore the missing manifest/archive/PO for previously published culture: ") + Culture); return false; }
		if (bArchive && bPO) { ExistingCultures.Add(Culture); }
	}
	if (bManifest && !ExistingCultures.Contains(GetDefault<UNKMLocalizationSettings>()->NativeCulture))
	{ Result.AddError(TEXT("NKMLOC-ONECLICK-PARTIAL-ARTIFACTS"), TEXT("The native culture's archive and PO must be restored before building an existing target.")); return false; }
	return true;
}

bool FNKMLocalizationPipelineRunner::Run(
	const FString& Mode,
	const bool bForcePOOverwrite,
	FNKMLocalizationResult& Result,
	FNKMLocalizationPipelineReport& Report,
	FNKMLocalizationPublishTransaction* Parent)
{
	FNKMLocalizationPipelineTask Task(Mode, bForcePOOverwrite);
	while (!Task.IsFinished()) { Task.Advance(); if (!Task.IsFinished()) { FPlatformProcess::Sleep(0.01f); } }
	Result.Diagnostics.Append(Task.GetResult().Diagnostics);
	Report = Task.GetReport();
	if (Report.bSucceeded && Parent)
	{
		FString Error;
		if (!Task.ForwardFileWrites(*Parent, Error)) { Result.AddError(TEXT("NKMLOC-JOURNAL-FORWARD"), Error); Report.bSucceeded = false; }
	}
	return Report.bSucceeded;
}

bool FNKMLocalizationPipelineRunner::WriteReport(
	const FString& ReportPath,
	const FNKMLocalizationPipelineReport& Report,
	const FNKMLocalizationResult& Result)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), ReportSchemaVersion);
	Root->SetStringField(TEXT("target"), GetTargetName());
	Root->SetStringField(TEXT("mode"), Report.Mode);
	Root->SetBoolField(TEXT("succeeded"), Report.bSucceeded);
	Root->SetStringField(TEXT("startedAtUtc"), Report.StartedAtUtc);
	Root->SetStringField(TEXT("finishedAtUtc"), Report.FinishedAtUtc);
	Root->SetNumberField(TEXT("sourceFileCount"), Report.SourceFileCount);
	Root->SetNumberField(TEXT("indexedTextCount"), Report.IndexedTextCount);
	Root->SetNumberField(TEXT("stringTableCount"), Report.StringTableCount);

	TArray<TSharedPtr<FJsonValue>> Stages;
	for (const FNKMLocalizationStageReport& Stage : Report.Stages)
	{
		TSharedRef<FJsonObject> StageJson = MakeShared<FJsonObject>();
		StageJson->SetStringField(TEXT("name"), Stage.Name);
		StageJson->SetStringField(TEXT("configPath"), Stage.ConfigPath);
		StageJson->SetNumberField(TEXT("exitCode"), Stage.ExitCode);
		StageJson->SetNumberField(TEXT("durationSeconds"), Stage.DurationSeconds);
		Stages.Add(MakeShared<FJsonValueObject>(StageJson));
	}
	Root->SetArrayField(TEXT("stages"), Stages);

	TArray<TSharedPtr<FJsonValue>> Diagnostics;
	for (const FNKMLocalizationDiagnostic& Diagnostic : Result.Diagnostics)
	{
		TSharedRef<FJsonObject> DiagnosticJson = MakeShared<FJsonObject>();
		DiagnosticJson->SetStringField(
			TEXT("severity"),
			Diagnostic.Severity == ENKMLocalizationDiagnosticSeverity::Error ? TEXT("error") : TEXT("warning"));
		DiagnosticJson->SetStringField(TEXT("code"), Diagnostic.Code);
		DiagnosticJson->SetStringField(TEXT("message"), Diagnostic.Message);
		DiagnosticJson->SetStringField(TEXT("tableId"), Diagnostic.TableId);
		DiagnosticJson->SetStringField(TEXT("key"), Diagnostic.Key);
		Diagnostics.Add(MakeShared<FJsonValueObject>(DiagnosticJson));
	}
	Root->SetArrayField(TEXT("diagnostics"), Diagnostics);

	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	return FJsonSerializer::Serialize(Root, Writer) && SaveJsonAtomically(ReportPath, Json);
}

TArray<FString> FNKMLocalizationPipelineRunner::GetCultures()
{
	return GetDefault<UNKMLocalizationSettings>()->SupportedCultures;
}
