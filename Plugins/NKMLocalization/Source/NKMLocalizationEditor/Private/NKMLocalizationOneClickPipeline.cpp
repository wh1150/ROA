#include "NKMLocalizationOneClickPipeline.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "NKMLocalizationPathConfigurator.h"
#include "NKMLocalizationSettings.h"
#include "NKMStringTableSynchronizer.h"
#include "NKMTextBindingCoverageValidator.h"
#include "Internationalization/StringTable.h"
#include "Misc/PackageName.h"

namespace
{
	const FNKMLocalizationOneClickPipelineTask* ActiveBuildAll = nullptr;
	enum class EExistingArtifactState : uint8
	{
		None,
		Complete,
		Partial
	};

	EExistingArtifactState GetExistingArtifactState()
	{
		TArray<FString> Cultures;
		FNKMLocalizationResult Result;
		if (!FNKMLocalizationPipelineRunner::GetExistingCultures(Cultures, Result)) { return EExistingArtifactState::Partial; }
		return Cultures.IsEmpty() ? EExistingArtifactState::None : EExistingArtifactState::Complete;
	}

	bool RunStage(
		const FString& Mode,
		const bool bForcePOOverwrite,
		FNKMLocalizationResult& Result,
		FNKMLocalizationPipelineReport& AggregateReport)
	{
		FNKMLocalizationPipelineReport StageReport;
		const bool bSucceeded = FNKMLocalizationPipelineRunner::Run(
			Mode,
			bForcePOOverwrite,
			Result,
			StageReport);
		AggregateReport.Stages.Append(StageReport.Stages);
		return bSucceeded;
	}
}

FNKMLocalizationOneClickPipelineTask::FNKMLocalizationOneClickPipelineTask(const bool bInForcePOOverwrite)
	: bForcePOOverwrite(bInForcePOOverwrite)
{
	ConfigurationSignature = FNKMLocalizationPipelineRunner::GetConfigurationSignature();
	Report.Mode = TEXT("OneClick");
	Report.StartedAtUtc = FDateTime::UtcNow().ToIso8601();
	if (ActiveBuildAll)
	{
		Result.AddError(TEXT("NKMLOC-PIPELINE-BUSY"), TEXT("Another Build All Localization operation is running."));
		Finish(false);
		return;
	}
	ActiveBuildAll = this;
	FString Error;
	if (!Publication.Begin(Error)) { Result.AddError(TEXT("NKMLOC-TARGET-LOCK"), Error); Finish(false); }
}

FNKMLocalizationOneClickPipelineTask::~FNKMLocalizationOneClickPipelineTask()
{
	// Stop our child before the enclosing publication journal restores its outputs.
	ActiveStage.Reset();
	if (!bFinished) { Finish(false); }
}

bool FNKMLocalizationOneClickPipelineTask::IsRunning() { return ActiveBuildAll != nullptr; }

int32 FNKMLocalizationOneClickPipelineTask::GetTotalStepCount()
{
	return 13;
}

FString FNKMLocalizationOneClickPipelineTask::GetStageName(const int32 StepIndex)
{
	static const TCHAR* StageNames[] = {
		TEXT("Configuring localization paths"),
		TEXT("Validating text bindings"),
		TEXT("Indexing source texts"),
		TEXT("Saving the text index and checking artifacts"),
		TEXT("Importing existing PO translations"),
		TEXT("Compiling existing translations"),
		TEXT("Synchronizing String Tables"),
		TEXT("Gathering source text"),
		TEXT("Exporting PO files"),
		TEXT("Importing translated PO files"),
		TEXT("Compiling LocRes files"),
		TEXT("Verifying localization outputs"),
		TEXT("Refreshing the unified text index")};
	return StepIndex >= 0 && StepIndex < UE_ARRAY_COUNT(StageNames) ? StageNames[StepIndex] : FString();
}

float FNKMLocalizationOneClickPipelineTask::CalculateProgressFraction(const int32 CompletedSteps)
{
	return static_cast<float>(FMath::Clamp(CompletedSteps, 0, GetTotalStepCount()))
		/ static_cast<float>(GetTotalStepCount());
}

float FNKMLocalizationOneClickPipelineTask::GetProgressFraction() const
{
	return CalculateProgressFraction(CompletedStepCount);
}

FString FNKMLocalizationOneClickPipelineTask::GetCurrentStageName() const
{
	if (bFinished)
	{
		return LastStageName;
	}
	const FString LiveStatus = ActiveStage ? ActiveStage->GetLiveStatus() : FString();
	return GetStageName(CompletedStepCount) + (LiveStatus.IsEmpty() ? FString() : TEXT(" | ") + LiveStatus);
}

void FNKMLocalizationOneClickPipelineTask::Finish(const bool bInSucceeded)
{
	bFinished = true;
	bSucceeded = bInSucceeded;
	Report.bSucceeded = bSucceeded;
	Report.FinishedAtUtc = FDateTime::UtcNow().ToIso8601();
	if (bSucceeded)
	{
		FString Error;
		if (!Publication.Commit(&Error))
		{ bSucceeded = Report.bSucceeded = false; Result.AddError(TEXT("NKMLOC-JOURNAL-COMMIT"), Error); }
	}
	if (!bSucceeded)
	{
		FString Error;
		if (!Publication.Rollback(Error)) { Result.AddError(TEXT("NKMLOC-ONECLICK-ROLLBACK"), Error); }
	}
	if (ActiveBuildAll == this) { ActiveBuildAll = nullptr; }
}

void FNKMLocalizationOneClickPipelineTask::Advance()
{
	if (bFinished)
	{
		return;
	}
	if (!ConfigurationSignature.Equals(FNKMLocalizationPipelineRunner::GetConfigurationSignature(), ESearchCase::CaseSensitive))
	{
		ActiveStage.Reset();
		Result.AddError(TEXT("NKMLOC-CONFIG-CHANGED"), TEXT("Localization settings changed during Build All. The run was cancelled; retry with the new settings."));
		Finish(false);
		return;
	}
	if (bCancelRequested && !ActiveStage)
	{
		LastStageName = TEXT("Cancelled");
		Result.AddWarning(TEXT("NKMLOC-ONECLICK-CANCELLED"), TEXT("Build All Localization was cancelled between stages."));
		Finish(false);
		return;
	}

	LastStageName = GetStageName(CompletedStepCount);
	bool bStepSucceeded;
	const bool bProcessStage = (CompletedStepCount == 4 || CompletedStepCount == 5 || CompletedStepCount == 7
		|| CompletedStepCount == 8 || CompletedStepCount == 9 || CompletedStepCount == 10);
	if (bProcessStage && !((CompletedStepCount == 4 || CompletedStepCount == 5) && !bHasCompleteArtifacts))
	{
		if (!ActiveStage)
		{
			const FString Mode = CompletedStepCount == 7 ? TEXT("Gather") : CompletedStepCount == 8 ? TEXT("Export")
				: (CompletedStepCount == 4 || CompletedStepCount == 9) ? TEXT("Import") : TEXT("Compile");
			ActiveStage = MakeUnique<FNKMLocalizationPipelineTask>(Mode, CompletedStepCount == 7 && bForcePOOverwrite,
				CompletedStepCount == 4 || CompletedStepCount == 5 ? ExistingCultures : TArray<FString>());
		}
		ActiveStage->Advance();
		if (!ActiveStage->IsFinished()) { return; }
		Result.Diagnostics.Append(ActiveStage->GetResult().Diagnostics);
		Report.Stages.Append(ActiveStage->GetReport().Stages);
		bStepSucceeded = ActiveStage->GetReport().bSucceeded;
		if (bStepSucceeded)
		{
			FString Error;
			if (!ActiveStage->ForwardFileWrites(Publication, Error))
			{ Result.AddError(TEXT("NKMLOC-JOURNAL-FORWARD"), Error); bStepSucceeded = false; }
		}
		ActiveStage.Reset();
	}
	else { bStepSucceeded = ExecuteCurrentStep(); }
	++CompletedStepCount;
	if (!bStepSucceeded)
	{
		Finish(false);
	}
	else if (CompletedStepCount == GetTotalStepCount())
	{
		Finish(!Result.HasErrors());
	}
}

bool FNKMLocalizationOneClickPipelineTask::ExecuteCurrentStep()
{
	switch (CompletedStepCount)
	{
	case 0:
		if (!FNKMLocalizationPipelineRunner::CaptureArtifacts(Publication, Result, true) || !FNKMLocalizationPathConfigurator::Apply(Result)) { return false; }
		// Apply may normalize paths in the same game-thread step; those are our own changes.
		ConfigurationSignature = FNKMLocalizationPipelineRunner::GetConfigurationSignature();
		return true;
	case 1:
		return FNKMTextBindingCoverageValidator::ValidateConfiguredProfiles(Result);
	case 2:
		if (!FNKMLocalizationTextIndexBuilder::Build(Index, Result))
		{
			return false;
		}
		Report.SourceFileCount = Index.Documents.Num();
		for (const auto& Entry : Index.Entries)
		{
			if (Entry.Origin != ENKMLocalizationTextOrigin::ManualStringTable && Entry.Origin != ENKMLocalizationTextOrigin::DataTable) { continue; }
			const FString ObjectPath = Entry.AssetPath + TEXT(".") + FPackageName::GetLongPackageAssetName(Entry.AssetPath);
			if (auto* Asset = FindObject<UObject>(nullptr, *ObjectPath); Asset && Asset->GetPackage()->IsDirty())
			{ Result.AddError(TEXT("NKMLOC-MANUAL-UNSAVED"), TEXT("Save DataTables and manual String Tables before Build All: ") + Entry.AssetPath); return false; }
		}
		Report.IndexedTextCount = Index.Entries.Num();
		if (!FNKMLocalizationTextIndexBuilder::ValidateTranslations(Index, Result)) { return false; }
		{
			TSet<FString> Tables;
			for (const FNKMLocalizationIndexedText& Entry : Index.Entries)
			{
				if (Entry.Origin != ENKMLocalizationTextOrigin::DataTable && !Entry.AssetPath.IsEmpty()) { Tables.Add(Entry.AssetPath); }
			}
			Report.StringTableCount = Tables.Num();
		}
		if (Report.IndexedTextCount == 0)
		{
			if (GetExistingArtifactState() != EExistingArtifactState::None)
			{
				Result.AddError(TEXT("NKMLOC-ONECLICK-EMPTY"), TEXT("Current sources contain no texts but localization outputs exist. Check paths before replacing existing translations."));
				return false;
			}
			LastStageName = TEXT("No source texts; no files exported");
			CompletedStepCount = GetTotalStepCount() - 1;
			Finish(true);
			return true;
		}
		return true;
	case 3:
		if (!FNKMLocalizationTextIndexBuilder::WriteJson(
			FNKMLocalizationTextIndexBuilder::GetDefaultOutputPath(),
			Index,
			Result))
		{
			return false;
		}
		{
			if (!FNKMLocalizationPipelineRunner::GetExistingCultures(ExistingCultures, Result))
			{
				return false;
			}
			bHasCompleteArtifacts = !ExistingCultures.IsEmpty();
		}
		return true;
	case 4:
		return !bHasCompleteArtifacts || RunStage(TEXT("Import"), false, Result, Report);
	case 5:
		return !bHasCompleteArtifacts || RunStage(TEXT("Compile"), false, Result, Report);
	case 6:
		{
			const FNKMLocalizationDocument MergedDocument =
				FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(Index);
			if (MergedDocument.Tables.IsEmpty()) { LastStageName = TEXT("String Table sync: not applicable (manual tables)"); return true; }
			TArray<FNKMStringTableDiff> Diffs;
			return FNKMStringTableSynchronizer::Sync(MergedDocument, Diffs, Result, &Publication);
		}
	case 7:
		return RunStage(TEXT("Gather"), bForcePOOverwrite, Result, Report);
	case 8:
		return RunStage(TEXT("Export"), false, Result, Report);
	case 9:
		return RunStage(TEXT("Import"), false, Result, Report);
	case 10:
		return RunStage(TEXT("Compile"), false, Result, Report);
	case 11:
		return RunStage(TEXT("Verify"), false, Result, Report);
	case 12:
		{
			FNKMLocalizationTextIndex RefreshedIndex;
			if (!FNKMLocalizationTextIndexBuilder::Build(RefreshedIndex, Result)
				|| !FNKMLocalizationTextIndexBuilder::WriteJson(
					FNKMLocalizationTextIndexBuilder::GetDefaultOutputPath(),
					RefreshedIndex,
					Result))
			{
				return false;
			}
			Index = MoveTemp(RefreshedIndex);
			Report.IndexedTextCount = Index.Entries.Num();
			return true;
		}
	default:
		return false;
	}
}

bool FNKMLocalizationOneClickPipeline::Run(
	const bool bForcePOOverwrite,
	FNKMLocalizationResult& Result,
	FNKMLocalizationPipelineReport& Report,
	FNKMLocalizationTextIndex& OutIndex)
{
	FNKMLocalizationOneClickPipelineTask Task(bForcePOOverwrite);
	while (!Task.IsFinished())
	{
		Task.Advance();
		if (!Task.IsFinished()) { FPlatformProcess::Sleep(0.01f); }
	}
	Result = Task.GetResult();
	Report = Task.GetReport();
	OutIndex = Task.GetIndex();
	return Task.WasSuccessful();
}
