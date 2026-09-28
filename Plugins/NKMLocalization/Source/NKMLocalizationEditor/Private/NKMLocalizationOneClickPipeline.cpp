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

bool FNKMLocalizationOneClickPipeline::Run(
	const bool bForcePOOverwrite,
	FNKMLocalizationResult& Result,
	FNKMLocalizationPipelineReport& Report,
	FNKMLocalizationTextIndex& OutIndex)
{
	Report = {};
	Report.Mode = TEXT("OneClick");
	Report.StartedAtUtc = FDateTime::UtcNow().ToIso8601();
	const auto Finish = [&Report](const bool bSucceeded)
	{
		Report.bSucceeded = bSucceeded;
		Report.FinishedAtUtc = FDateTime::UtcNow().ToIso8601();
		return bSucceeded;
	};

	if (!FNKMLocalizationPathConfigurator::Apply(Result)
		|| !FNKMTextBindingCoverageValidator::ValidateConfiguredProfiles(Result)
		|| !FNKMLocalizationTextIndexBuilder::Build(OutIndex, Result))
	{
		return Finish(false);
	}

	Report.SourceFileCount = OutIndex.Documents.Num();
	Report.IndexedTextCount = OutIndex.Entries.Num();
	TSet<FString> Tables;
	for (const FNKMLocalizationIndexedText& Entry : OutIndex.Entries)
	{
		if (Entry.Origin == ENKMLocalizationTextOrigin::NKMSource)
		{
			Tables.Add(Entry.Namespace);
		}
	}
	Report.StringTableCount = Tables.Num();

	if (Report.IndexedTextCount == 0)
	{
		Result.AddError(TEXT("NKMLOC-ONECLICK-EMPTY"), TEXT("No localization texts were found. Add at least one source entry before running the pipeline."));
		return Finish(false);
	}

	if (!FNKMLocalizationTextIndexBuilder::WriteJson(
		FNKMLocalizationTextIndexBuilder::GetDefaultOutputPath(),
		OutIndex,
		Result))
	{
		return Finish(false);
	}

	const EExistingArtifactState ArtifactState = GetExistingArtifactState();
	if (ArtifactState == EExistingArtifactState::Partial && !bForcePOOverwrite)
	{
		Result.AddError(
			TEXT("NKMLOC-ONECLICK-PARTIAL-ARTIFACTS"),
			TEXT("Existing localization artifacts are incomplete. Restore the missing manifest/archive/PO files, or use -ForcePOOverwrite only when discarding existing PO edits is intentional."));
		return Finish(false);
	}

	// Import first whenever a complete PO set already exists. This preserves translator edits
	// in the Unreal archives before Gather/Export refreshes those PO files.
	if (ArtifactState == EExistingArtifactState::Complete
		&& !RunStage(TEXT("ImportCompile"), false, Result, Report))
	{
		return Finish(false);
	}

	const FNKMLocalizationDocument MergedDocument =
		FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(OutIndex);
	TArray<FNKMStringTableDiff> Diffs;
	if (!FNKMStringTableSynchronizer::Sync(MergedDocument, Diffs, Result))
	{
		return Finish(false);
	}

	if (!RunStage(TEXT("GatherExport"), bForcePOOverwrite, Result, Report)
		|| !RunStage(TEXT("ImportCompile"), false, Result, Report)
		|| !RunStage(TEXT("Verify"), false, Result, Report))
	{
		return Finish(false);
	}

	FNKMLocalizationTextIndex RefreshedIndex;
	if (!FNKMLocalizationTextIndexBuilder::Build(RefreshedIndex, Result)
		|| !FNKMLocalizationTextIndexBuilder::WriteJson(
			FNKMLocalizationTextIndexBuilder::GetDefaultOutputPath(),
			RefreshedIndex,
			Result))
	{
		return Finish(false);
	}
	OutIndex = MoveTemp(RefreshedIndex);
	Report.IndexedTextCount = OutIndex.Entries.Num();
	return Finish(!Result.HasErrors());
}
