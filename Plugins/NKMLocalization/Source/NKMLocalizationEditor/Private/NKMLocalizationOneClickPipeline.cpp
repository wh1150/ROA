#include "NKMLocalizationOneClickPipeline.h"

#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "NKMLocalizationPathConfigurator.h"
#include "NKMLocalizationSettings.h"
#include "NKMStringTableSynchronizer.h"
#include "NKMTextBindingCoverageValidator.h"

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
		const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
		const FString TargetRoot = FPaths::ConvertRelativePathToFull(
			FPaths::ProjectDir() / Settings->GetNormalizedLocalizationTargetRoot());
		int32 ExistingCount = 0;
		int32 ExpectedCount = 1;
		if (FPaths::FileExists(TargetRoot / (Settings->LocalizationTargetName + TEXT(".manifest"))))
		{
			++ExistingCount;
		}
		for (const FString& Culture : Settings->SupportedCultures)
		{
			ExpectedCount += 2;
			const FString CultureRoot = TargetRoot / Culture;
			if (FPaths::FileExists(CultureRoot / (Settings->LocalizationTargetName + TEXT(".archive"))))
			{
				++ExistingCount;
			}
			if (FPaths::FileExists(CultureRoot / (Settings->LocalizationTargetName + TEXT(".po"))))
			{
				++ExistingCount;
			}
		}

		if (ExistingCount == 0)
		{
			return EExistingArtifactState::None;
		}
		return ExistingCount == ExpectedCount
			? EExistingArtifactState::Complete
			: EExistingArtifactState::Partial;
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
	Report.Mode = TEXT("OneClick");
	Report.StartedAtUtc = FDateTime::UtcNow().ToIso8601();
	if (ActiveBuildAll)
	{
		Result.AddError(TEXT("NKMLOC-PIPELINE-BUSY"), TEXT("Another Build All Localization operation is running."));
		Finish(false);
		return;
	}
	ActiveBuildAll = this;
}

FNKMLocalizationOneClickPipelineTask::~FNKMLocalizationOneClickPipelineTask()
{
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
	return GetStageName(CompletedStepCount);
}

void FNKMLocalizationOneClickPipelineTask::Finish(const bool bInSucceeded)
{
	bFinished = true;
	bSucceeded = bInSucceeded;
	Report.bSucceeded = bSucceeded;
	Report.FinishedAtUtc = FDateTime::UtcNow().ToIso8601();
	if (ActiveBuildAll == this) { ActiveBuildAll = nullptr; }
}

void FNKMLocalizationOneClickPipelineTask::Advance()
{
	if (bFinished)
	{
		return;
	}
	if (bCancelRequested)
	{
		LastStageName = TEXT("Cancelled");
		Result.AddWarning(TEXT("NKMLOC-ONECLICK-CANCELLED"), TEXT("Build All Localization was cancelled between stages."));
		Finish(false);
		return;
	}

	LastStageName = GetStageName(CompletedStepCount);
	const bool bStepSucceeded = ExecuteCurrentStep();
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
		return FNKMLocalizationPathConfigurator::Apply(Result);
	case 1:
		return FNKMTextBindingCoverageValidator::ValidateConfiguredProfiles(Result);
	case 2:
		if (!FNKMLocalizationTextIndexBuilder::Build(Index, Result))
		{
			return false;
		}
		Report.SourceFileCount = Index.Documents.Num();
		Report.IndexedTextCount = Index.Entries.Num();
		{
			TSet<FString> Tables;
			for (const FNKMLocalizationIndexedText& Entry : Index.Entries)
			{
				if (Entry.Origin == ENKMLocalizationTextOrigin::NKMSource)
				{
					Tables.Add(Entry.Namespace);
				}
			}
			Report.StringTableCount = Tables.Num();
		}
		if (Report.IndexedTextCount == 0)
		{
			Result.AddError(TEXT("NKMLOC-ONECLICK-EMPTY"), TEXT("No localization texts were found. Add at least one source entry before running the pipeline."));
			return false;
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
			const EExistingArtifactState ArtifactState = GetExistingArtifactState();
			bHasCompleteArtifacts = ArtifactState == EExistingArtifactState::Complete;
			if (ArtifactState == EExistingArtifactState::Partial && !bForcePOOverwrite)
			{
				Result.AddError(
					TEXT("NKMLOC-ONECLICK-PARTIAL-ARTIFACTS"),
					TEXT("Existing localization artifacts are incomplete. Restore the missing manifest/archive/PO files, or use -ForcePOOverwrite only when discarding existing PO edits is intentional."));
				return false;
			}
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
			TArray<FNKMStringTableDiff> Diffs;
			return FNKMStringTableSynchronizer::Sync(MergedDocument, Diffs, Result);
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
	}
	Result = Task.GetResult();
	Report = Task.GetReport();
	OutIndex = Task.GetIndex();
	return Task.WasSuccessful();
}
