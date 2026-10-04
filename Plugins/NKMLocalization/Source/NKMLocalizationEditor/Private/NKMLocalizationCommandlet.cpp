#include "NKMLocalizationCommandlet.h"

#include "NKMLocalizationEditorLog.h"
#include "NKMLocalizationOneClickPipeline.h"
#include "NKMLocalizationPipelineRunner.h"
#include "NKMLocalizationPublishTransaction.h"
#include "NKMLocalizationTargetLock.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "NKMLocalizationTextIndex.h"
#include "NKMLocalizationPathConfigurator.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationSourceReader.h"
#include "NKMLocalizationValidator.h"
#include "NKMGameplayTextCsvAuditor.h"
#include "NKMStringTableSynchronizer.h"
#include "NKMTextBindingMigrator.h"
#include "NKMTextBindingCoverageValidator.h"
#include "NKMTextBindingReconciler.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	void LogDiagnostics(const FNKMLocalizationResult& Result)
	{
		for (const FNKMLocalizationDiagnostic& Diagnostic : Result.Diagnostics)
		{
			if (Diagnostic.Severity == ENKMLocalizationDiagnosticSeverity::Error)
			{
				UE_LOG(LogNKMLocalization, Error, TEXT("%s"), *Diagnostic.ToString());
			}
			else
			{
				UE_LOG(LogNKMLocalization, Warning, TEXT("%s"), *Diagnostic.ToString());
			}
		}
	}
#if WITH_DEV_AUTOMATION_TESTS
	int32 RunPublicationFixture(const FString& Params)
	{
		FString Fixture, Case;
		FParse::Value(*Params, TEXT("Fixture="), Fixture); FParse::Value(*Params, TEXT("Case="), Case);
		FGuid Id;
		if (!FGuid::ParseExact(Fixture, EGuidFormats::Digits, Id)) { return 2; }
		const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("Automation/PublicationProcess") / Fixture;
		GetMutableDefault<UNKMLocalizationSettings>()->LocalizationTargetName = TEXT("PublicationTest_") + Fixture;
		IFileManager::Get().MakeDirectory(*Root, true);
		FString Error;
		if (Case == TEXT("Probe") || Case == TEXT("Hold"))
		{
			FNKMLocalizationTargetLock Lock;
			const bool bAvailable = Lock.Acquire(Error);
			FFileHelper::SaveStringToFile(bAvailable ? TEXT("available") : TEXT("busy"), *(Root / TEXT("Probe.txt")));
			if (Case == TEXT("Hold") && bAvailable)
			{
				const double Start = FPlatformTime::Seconds();
				while (FPlatformTime::Seconds() - Start < 40.0) { FPlatformProcess::Sleep(0.02f); }
			}
			return 0;
		}
		if (Case != TEXT("CrashRecorded") && Case != TEXT("CrashUnknown") && Case != TEXT("CrashLiveChild") && Case != TEXT("CrashNested")) { return 2; }
		const FString Existing = Root / TEXT("Existing.txt"), Created = Root / TEXT("Created.txt");
		if (!FFileHelper::SaveStringToFile(TEXT("original"), *Existing)) { return 3; }
		FNKMLocalizationPublishTransaction Publication;
		if (!Publication.CaptureFile(Existing, Error, true) || !Publication.CaptureFile(Created, Error, true)) { return 3; }
		if (!FFileHelper::SaveStringToFile(TEXT("stage output"), *Existing) || !FFileHelper::SaveStringToFile(TEXT("new output"), *Created)) { return 3; }
		if (Case != TEXT("CrashUnknown") && (!Publication.RecordFileWrite(Existing, Error) || !Publication.RecordFileWrite(Created, Error))) { return 3; }
		if (Case == TEXT("CrashLiveChild"))
		{
			uint32 Pid = 0; FParse::Value(*Params, TEXT("ChildPID="), Pid);
			if (!Pid || !Publication.SetChildProcess(Pid, Error)) { return 3; }
		}
		if (Case == TEXT("CrashNested"))
		{
			FNKMLocalizationPublishTransaction Nested;
			if (!Nested.CaptureFile(Existing, Error, true)
				|| !FFileHelper::SaveStringToFile(TEXT("nested output"), *Existing)
				|| !Nested.RecordFileWrite(Existing, Error)) { return 3; }
			FPlatformMisc::RequestExitWithStatus(true, 37);
		}
		// Deliberately bypass destructors in this GUID-scoped test child only.
		FPlatformMisc::RequestExitWithStatus(true, 37);
		return 37;
	}
#endif
}

UNKMLocalizationCommandlet::UNKMLocalizationCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UNKMLocalizationCommandlet::Main(const FString& Params)
{
	FString Mode;
	FParse::Value(*Params, TEXT("Mode="), Mode);
#if WITH_DEV_AUTOMATION_TESTS
	if (Mode == TEXT("PublicationFixture")) { return RunPublicationFixture(Params); }
#endif

	if (Mode.IsEmpty())
	{
		UE_LOG(LogNKMLocalization, Error, TEXT("Usage: -run=NKMLocalization -Mode=BuildIndex|OneClick|Validate|SyncAsset|SyncSource|GatherExport|ImportCompile|Verify|AuditCsv|EnsureTarget|ApplyPaths|MigrateBindings|ReconcileBindings|ValidateCoverage [-BindingProfile=<name>] [-Input=<record.csv>] [-Source=<localization.json>] [-Index=<json>] [-Report=<json>]"));
		return 1;
	}
	if (Mode == TEXT("StageWorker"))
	{
		FString Config, Ready, Token;
		uint32 OwnerPid = 0;
		FParse::Value(*Params, TEXT("Config="), Config);
		FParse::Value(*Params, TEXT("ReadyFile="), Ready);
		FParse::Value(*Params, TEXT("Token="), Token);
		FParse::Value(*Params, TEXT("OwnerPID="), OwnerPid);
		const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("NKMLocalization/StageConfigs");
		if (!OwnerPid || Token.Len() != 32 || !FPaths::IsUnderDirectory(Config, Root) || !FPaths::IsUnderDirectory(Ready, Root)
			|| !FPaths::IsSamePath(FPaths::GetPath(Config), FPaths::GetPath(Ready))) { return 2; }
		FProcHandle Owner = FPlatformProcess::OpenProcess(OwnerPid);
		const double Started = FPlatformTime::Seconds();
		FString Authorization;
		while (Owner.IsValid() && FPlatformProcess::IsProcRunning(Owner) && FPlatformTime::Seconds() - Started < 20.0)
		{
			if (FFileHelper::LoadFileToString(Authorization, *Ready) && Authorization == Token) { break; }
			FPlatformProcess::Sleep(0.02f);
		}
		const bool bAuthorized = Owner.IsValid() && FPlatformProcess::IsProcRunning(Owner) && Authorization == Token;
		if (Owner.IsValid()) { FPlatformProcess::CloseProc(Owner); }
		if (!bAuthorized) { UE_LOG(LogNKMLocalization, Error, TEXT("Stage worker was not authorized by a durable parent journal.")); return 2; }
		// GatherText is MinimalAPI; invoke Main through the exported UCommandlet interface.
		UClass* WorkerClass = LoadClass<UCommandlet>(nullptr, TEXT("/Script/UnrealEd.GatherTextCommandlet"));
		// Asset gathering can collect garbage; a raw local pointer would leave this
		// nested commandlet collectible while Main is still executing.
		TStrongObjectPtr<UCommandlet> Worker(WorkerClass ? NewObject<UCommandlet>(GetTransientPackage(), WorkerClass) : nullptr);
		return Worker ? Worker->Main(FString::Printf(TEXT("-Config=\"%s\" -DisableSCCSubmit"), *Config)) : 2;
	}

	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	FString RequestedTarget;
	FParse::Value(*Params, TEXT("Target="), RequestedTarget);
	if (!RequestedTarget.IsEmpty() && !RequestedTarget.Equals(Settings->LocalizationTargetName, ESearchCase::CaseSensitive))
	{
		UE_LOG(LogNKMLocalization, Error, TEXT("Requested target '%s' does not match Project Settings target '%s'."), *RequestedTarget, *Settings->LocalizationTargetName);
		return 1;
	}
	if (Mode.Equals(TEXT("Recover"), ESearchCase::IgnoreCase))
	{
		FString Error;
		if (!FNKMLocalizationTargetLock::Recover(Error, FParse::Param(*Params, TEXT("RestoreInterruptedFiles"))))
		{ UE_LOG(LogNKMLocalization, Error, TEXT("NKMLOC-RECOVERY: %s"), *Error); return 1; }
		UE_LOG(LogNKMLocalization, Display, TEXT("Interrupted publication recovery completed for target '%s'."), *Settings->LocalizationTargetName);
		return 0;
	}
	FNKMLocalizationTargetLock TargetLock;
	const bool bWrites = Mode.Equals(TEXT("OneClick"), ESearchCase::IgnoreCase) || Mode.Equals(TEXT("SyncAsset"), ESearchCase::IgnoreCase)
		|| Mode.Equals(TEXT("SyncSource"), ESearchCase::IgnoreCase) || Mode.Equals(TEXT("GatherExport"), ESearchCase::IgnoreCase)
		|| Mode.Equals(TEXT("ImportCompile"), ESearchCase::IgnoreCase) || Mode.Equals(TEXT("EnsureTarget"), ESearchCase::IgnoreCase)
		|| Mode.Equals(TEXT("ApplyPaths"), ESearchCase::IgnoreCase) || Mode.Equals(TEXT("MigrateBindings"), ESearchCase::IgnoreCase);
	FString LockError;
	if (bWrites && !TargetLock.Acquire(LockError)) { UE_LOG(LogNKMLocalization, Error, TEXT("NKMLOC-TARGET-LOCK: %s"), *LockError); return 1; }

	if (Mode.Equals(TEXT("EnsureTarget"), ESearchCase::IgnoreCase)
		|| Mode.Equals(TEXT("ApplyPaths"), ESearchCase::IgnoreCase))
	{
		FNKMLocalizationResult Result;
		const bool bSucceeded = FNKMLocalizationPathConfigurator::Apply(Result);
		LogDiagnostics(Result);
		UE_LOG(
			LogNKMLocalization,
			Display,
			TEXT("Unreal localization target '%s' synchronization %s."),
			*Settings->LocalizationTargetName,
			bSucceeded ? TEXT("succeeded") : TEXT("failed"));
		return bSucceeded ? 0 : 1;
	}

	if (Mode.Equals(TEXT("MigrateBindings"), ESearchCase::IgnoreCase))
	{
		FNKMLocalizationResult Result;
		const bool bSucceeded = FNKMTextBindingMigrator::MigrateConfiguredProfiles(
			FParse::Param(*Params, TEXT("ForceBindingSourceOverwrite")),
			Result);
		LogDiagnostics(Result);
		return bSucceeded ? 0 : 1;
	}

	if (Mode.Equals(TEXT("ReconcileBindings"), ESearchCase::IgnoreCase)
		|| Mode.Equals(TEXT("ValidateCoverage"), ESearchCase::IgnoreCase))
	{
		FString BindingProfileName;
		FString Input;
		FString Source;
		FParse::Value(*Params, TEXT("BindingProfile="), BindingProfileName);
		FParse::Value(*Params, TEXT("Input="), Input);
		FParse::Value(*Params, TEXT("Source="), Source);
		const FNKMTextBindingProfile* BindingProfile = Settings->FindTextBindingProfile(FName(*BindingProfileName));
		FNKMLocalizationResult Result;
		if (!BindingProfile)
		{
			Result.AddError(TEXT("NKMLOC_BINDING_PROFILE"), FString::Printf(TEXT("Unknown binding profile '%s'."), *BindingProfileName));
			LogDiagnostics(Result);
			return 1;
		}

		if (Source.IsEmpty())
		{
			Source = Settings->GetNormalizedAuthoringSourceRoot() / BindingProfile->AuthoringSourceFile;
		}
		if (FPaths::IsRelative(Source)) Source = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Source);

		FNKMLocalizationSourceContext Context;
		Context.Target = Settings->LocalizationTargetName;
		Context.NativeCulture = Settings->NativeCulture;
		FNKMLocalizationDocument Document;
		if (!FNKMLocalizationSourceReader::LoadFile(Source, Context, Document, Result)
			|| !FNKMLocalizationValidator::Validate(Document, Result))
		{
			LogDiagnostics(Result);
			return 1;
		}

		TUniquePtr<INKMLocalizationRecordProvider> Provider = FNKMLocalizationRecordProviderFactory::Create(*BindingProfile, Input, Result);
		if (!Provider)
		{
			LogDiagnostics(Result);
			return 1;
		}

		if (Mode.Equals(TEXT("ReconcileBindings"), ESearchCase::IgnoreCase))
		{
			FNKMTextBindingReconcileReport ReconcileReport;
			const bool bSucceeded = FNKMTextBindingReconciler::Reconcile(*BindingProfile, *Provider, Document, ReconcileReport, Result);
			LogDiagnostics(Result);
			UE_LOG(LogNKMLocalization, Display, TEXT("Binding reconcile '%s': records=%d added=%d metadata=%d orphans=%d. Use the editor dashboard to enter native text and save."), *BindingProfileName, ReconcileReport.RecordCount, ReconcileReport.AddedKeys.Num(), ReconcileReport.UpdatedMetadataKeys.Num(), ReconcileReport.OrphanKeys.Num());
			return bSucceeded ? 0 : 1;
		}

		FNKMTextBindingCoverageReport CoverageReport;
		const bool bSucceeded = FNKMTextBindingCoverageValidator::Validate(*BindingProfile, *Provider, Document, CoverageReport, Result);
		LogDiagnostics(Result);
		UE_LOG(LogNKMLocalization, Display, TEXT("Binding coverage '%s': records=%d expected=%d missing=%d invalid=%d orphans=%d."), *BindingProfileName, CoverageReport.RecordCount, CoverageReport.ExpectedKeyCount, CoverageReport.MissingKeys.Num(), CoverageReport.InvalidMetadataKeys.Num(), CoverageReport.OrphanKeys.Num());
		return bSucceeded ? 0 : 1;
	}

	if (Mode.Equals(TEXT("AuditCsv"), ESearchCase::IgnoreCase))
	{
		FString Input;
		FString Source;
		FParse::Value(*Params, TEXT("Input="), Input);
		FParse::Value(*Params, TEXT("Source="), Source);
		if (Input.IsEmpty() || Source.IsEmpty())
		{
			UE_LOG(LogNKMLocalization, Error, TEXT("AuditCsv requires -Input=<gameplay.csv> and -Source=<localization.json|csv>."));
			return 1;
		}
		if (FPaths::IsRelative(Input)) Input = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Input);
		if (FPaths::IsRelative(Source)) Source = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Source);

		FNKMLocalizationSourceContext SourceContext;
		SourceContext.Target = Settings->LocalizationTargetName;
		SourceContext.NativeCulture = Settings->NativeCulture;
		FParse::Value(*Params, TEXT("TableId="), SourceContext.TableId);
		FParse::Value(*Params, TEXT("AssetPath="), SourceContext.AssetPath);
		FNKMLocalizationDocument Document;
		FNKMLocalizationResult Result;
		if (!FNKMLocalizationSourceReader::LoadFile(Source, SourceContext, Document, Result)
			|| !FNKMLocalizationValidator::Validate(Document, Result))
		{
			LogDiagnostics(Result);
			return 1;
		}

		FString DefaultTableValue;
		FParse::Value(*Params, TEXT("DefaultTableId="), DefaultTableValue);
		FString ColumnsValue;
		FParse::Value(*Params, TEXT("Columns="), ColumnsValue);
		TArray<FString> Columns;
		ColumnsValue.ParseIntoArray(Columns, TEXT(","), true);
		for (FString& Column : Columns) Column.TrimStartAndEndInline();

		FNKMGameplayTextCsvAuditReport AuditReport;
		const bool bSucceeded = FNKMGameplayTextCsvAuditor::AuditFile(
			Input,
			Document,
			FName(*DefaultTableValue),
			Columns,
			AuditReport,
			Result);
		for (const FNKMGameplayTextCsvIssue& Issue : AuditReport.Issues)
		{
			UE_LOG(LogNKMLocalization, Error, TEXT("%s [row=%d column=%s value=%s]: %s"), *Issue.Code, Issue.Row, *Issue.Column, *Issue.Value, *Issue.Message);
		}

		FString ReportPath;
		if (!FParse::Value(*Params, TEXT("Report="), ReportPath))
		{
			ReportPath = FPaths::ProjectSavedDir() / FString::Printf(TEXT("NKMLocalization/%sCsvAudit.json"), *Settings->LocalizationTargetName);
		}
		else if (FPaths::IsRelative(ReportPath))
		{
			ReportPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), ReportPath);
		}
		if (!FNKMGameplayTextCsvAuditor::WriteReport(ReportPath, AuditReport))
		{
			Result.AddError(TEXT("NKMLOC_AUDIT_REPORT"), FString::Printf(TEXT("Failed to write CSV audit report '%s'."), *ReportPath));
		}
		LogDiagnostics(Result);
		UE_LOG(LogNKMLocalization, Display, TEXT("Gameplay CSV audit checked %d reference(s), found %d issue(s)."), AuditReport.CheckedReferenceCount, AuditReport.Issues.Num());
		return bSucceeded && !Result.HasErrors() ? 0 : 1;
	}

	if (Mode.Equals(TEXT("BuildIndex"), ESearchCase::IgnoreCase))
	{
		FNKMLocalizationResult Result;
		FNKMLocalizationTextIndex Index;
		FString IndexPath;
		if (!FParse::Value(*Params, TEXT("Index="), IndexPath))
		{
			IndexPath = FNKMLocalizationTextIndexBuilder::GetDefaultOutputPath();
		}
		else if (FPaths::IsRelative(IndexPath))
		{
			IndexPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), IndexPath);
		}
		const bool bSucceeded = FNKMLocalizationTextIndexBuilder::Build(Index, Result)
			&& FNKMLocalizationTextIndexBuilder::WriteJson(IndexPath, Index, Result);
		LogDiagnostics(Result);
		UE_LOG(LogNKMLocalization, Display, TEXT("Text index %s: sources=%d texts=%d. Output: %s"), bSucceeded ? TEXT("succeeded") : TEXT("failed"), Index.Documents.Num(), Index.Entries.Num(), *IndexPath);
		return bSucceeded && !Result.HasErrors() ? 0 : 1;
	}

	if (Mode.Equals(TEXT("OneClick"), ESearchCase::IgnoreCase))
	{
		FNKMLocalizationResult Result;
		FNKMLocalizationPipelineReport Report;
		FNKMLocalizationTextIndex Index;
		const bool bSucceeded = FNKMLocalizationOneClickPipeline::Run(
			FParse::Param(*Params, TEXT("ForcePOOverwrite")),
			Result,
			Report,
			Index);

		FString ReportPath;
		if (!FParse::Value(*Params, TEXT("Report="), ReportPath))
		{
			ReportPath = FPaths::ProjectSavedDir() / FString::Printf(TEXT("NKMLocalization/%sReport.json"), *Settings->LocalizationTargetName);
		}
		else if (FPaths::IsRelative(ReportPath))
		{
			ReportPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), ReportPath);
		}

		if (!FNKMLocalizationPipelineRunner::WriteReport(ReportPath, Report, Result))
		{
			Result.AddError(TEXT("NKMLOC-REPORT-WRITE"), FString::Printf(TEXT("Failed to write pipeline report '%s'."), *ReportPath));
		}
		LogDiagnostics(Result);
		UE_LOG(
			LogNKMLocalization,
			Display,
			TEXT("%s OneClick %s: sources=%d texts=%d tables=%d. Index: %s Report: %s"),
			*Settings->LocalizationTargetName,
			bSucceeded ? TEXT("succeeded") : TEXT("failed"),
			Report.SourceFileCount,
			Report.IndexedTextCount,
			Report.StringTableCount,
			*FNKMLocalizationTextIndexBuilder::GetDefaultOutputPath(),
			*ReportPath);
		return bSucceeded && !Result.HasErrors() ? 0 : 1;
	}

	const bool bPipelineOnlyMode = Mode.Equals(TEXT("GatherExport"), ESearchCase::IgnoreCase)
		|| Mode.Equals(TEXT("ImportCompile"), ESearchCase::IgnoreCase)
		|| Mode.Equals(TEXT("Verify"), ESearchCase::IgnoreCase);
	if (bPipelineOnlyMode)
	{
		FNKMLocalizationResult Result;
		if (!FNKMLocalizationPathConfigurator::Apply(Result))
		{
			LogDiagnostics(Result);
			return 1;
		}
		if ((Mode.Equals(TEXT("GatherExport"), ESearchCase::IgnoreCase)
			|| Mode.Equals(TEXT("Verify"), ESearchCase::IgnoreCase))
			&& !FNKMTextBindingCoverageValidator::ValidateConfiguredProfiles(Result))
		{
			LogDiagnostics(Result);
			return 1;
		}
		FNKMLocalizationPipelineReport Report;
		const bool bSucceeded = FNKMLocalizationPipelineRunner::Run(
			Mode,
			FParse::Param(*Params, TEXT("ForcePOOverwrite")),
			Result,
			Report);

		FString ReportPath;
		if (!FParse::Value(*Params, TEXT("Report="), ReportPath))
		{
			ReportPath = FPaths::ProjectSavedDir() / FString::Printf(TEXT("NKMLocalization/%sReport.json"), *Settings->LocalizationTargetName);
		}
		else if (FPaths::IsRelative(ReportPath))
		{
			ReportPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), ReportPath);
		}

		if (!FNKMLocalizationPipelineRunner::WriteReport(ReportPath, Report, Result))
		{
			Result.AddError(TEXT("NKMLOC-REPORT-WRITE"), FString::Printf(TEXT("Failed to write pipeline report '%s'."), *ReportPath));
		}

		LogDiagnostics(Result);
		UE_LOG(LogNKMLocalization, Display, TEXT("%s %s %s. Report: %s"), *Settings->LocalizationTargetName, *Mode, bSucceeded ? TEXT("succeeded") : TEXT("failed"), *ReportPath);
		return bSucceeded && !Result.HasErrors() ? 0 : 1;
	}

	FString Input;
	FParse::Value(*Params, TEXT("Input="), Input);
	if (Input.IsEmpty())
	{
		UE_LOG(LogNKMLocalization, Error, TEXT("Mode '%s' requires -Input=<json|csv>."), *Mode);
		return 1;
	}

	FNKMLocalizationSourceContext Context;
	Context.Target = Settings->LocalizationTargetName;
	Context.NativeCulture = Settings->NativeCulture;
	FParse::Value(*Params, TEXT("TableId="), Context.TableId);
	FParse::Value(*Params, TEXT("AssetPath="), Context.AssetPath);

	if (FPaths::IsRelative(Input))
	{
		Input = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Input);
	}

	FNKMLocalizationResult Result;
	FNKMLocalizationDocument Document;
	if (!FNKMLocalizationSourceReader::LoadFile(Input, Context, Document, Result)
		|| !FNKMLocalizationValidator::Validate(Document, Result))
	{
		LogDiagnostics(Result);
		return 1;
	}

	if (Mode.Equals(TEXT("Validate"), ESearchCase::IgnoreCase))
	{
		UE_LOG(LogNKMLocalization, Display, TEXT("Validated %d table(s) from %s."), Document.Tables.Num(), *Input);
		LogDiagnostics(Result);
		return 0;
	}

	if (Mode.Equals(TEXT("SyncAsset"), ESearchCase::IgnoreCase)
		|| Mode.Equals(TEXT("SyncSource"), ESearchCase::IgnoreCase))
	{
		if (!FNKMLocalizationPathConfigurator::Apply(Result))
		{
			LogDiagnostics(Result);
			return 1;
		}
		if (!FNKMTextBindingCoverageValidator::ValidateConfiguredProfiles(Result))
		{
			LogDiagnostics(Result);
			return 1;
		}
		FNKMLocalizationPublishTransaction Publication;
		FNKMLocalizationDocument Merged;
		TArray<FNKMStringTableDiff> Diffs;
		if (!FNKMLocalizationTextIndexBuilder::MergeRegisteredSource(Input, Document, Merged, Result)
			|| !FNKMLocalizationPipelineRunner::CaptureArtifacts(Publication, Result, true)
			|| !FNKMStringTableSynchronizer::Sync(Merged, Diffs, Result, &Publication))
		{
			LogDiagnostics(Result);
			return 1;
		}

		for (const FNKMStringTableDiff& Diff : Diffs)
		{
			UE_LOG(
				LogNKMLocalization,
				Display,
				TEXT("%s -> %s: +%d ~%d -%d namespace=%s"),
				*Diff.TableId,
				*Diff.AssetPath,
				Diff.Added,
				Diff.Updated,
				Diff.Removed,
				Diff.bNamespaceChanged ? TEXT("changed") : TEXT("unchanged"));
		}

		if (Mode.Equals(TEXT("SyncAsset"), ESearchCase::IgnoreCase))
		{
			if (!Publication.Commit(&LockError)) { Result.AddError(TEXT("NKMLOC-JOURNAL-COMMIT"), LockError); }
			LogDiagnostics(Result);
			return Result.HasErrors() ? 1 : 0;
		}

		FNKMLocalizationPipelineReport Report;
		const bool bSucceeded = FNKMLocalizationPipelineRunner::Run(
			TEXT("GatherExport"),
			FParse::Param(*Params, TEXT("ForcePOOverwrite")),
			Result,
			Report,
			&Publication);
		Report.Mode = TEXT("SyncSource");

		FString ReportPath;
		if (!FParse::Value(*Params, TEXT("Report="), ReportPath))
		{
			ReportPath = FPaths::ProjectSavedDir() / FString::Printf(TEXT("NKMLocalization/%sReport.json"), *Settings->LocalizationTargetName);
		}
		else if (FPaths::IsRelative(ReportPath))
		{
			ReportPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), ReportPath);
		}

		if (!FNKMLocalizationPipelineRunner::WriteReport(ReportPath, Report, Result))
		{
			Result.AddError(TEXT("NKMLOC-REPORT-WRITE"), FString::Printf(TEXT("Failed to write pipeline report '%s'."), *ReportPath));
		}

		if (bSucceeded && !Result.HasErrors() && !Publication.Commit(&LockError)) { Result.AddError(TEXT("NKMLOC-JOURNAL-COMMIT"), LockError); }
		LogDiagnostics(Result);
		return bSucceeded && !Result.HasErrors() ? 0 : 1;
	}

	UE_LOG(LogNKMLocalization, Error, TEXT("Unsupported Mode '%s'."), *Mode);
	return 1;
}
