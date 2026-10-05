#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationTypes.h"

class FNKMLocalizationPublishTransaction;

struct FNKMLocalizationStageReport
{
	FString Name;
	FString ConfigPath;
	int32 ExitCode = INDEX_NONE;
	double DurationSeconds = 0.0;
};

struct FNKMLocalizationPipelineReport
{
	FString Mode;
	FString StartedAtUtc;
	FString FinishedAtUtc;
	bool bSucceeded = false;
	int32 SourceFileCount = 0;
	int32 IndexedTextCount = 0;
	int32 StringTableCount = 0;
	TArray<FNKMLocalizationStageReport> Stages;
};

class NKMLOCALIZATIONEDITOR_API FNKMLocalizationPOLedger
{
public:
	static bool CheckCurrentState(FNKMLocalizationResult& Result);
	static bool Update(FNKMLocalizationResult& Result);

	/** Pure comparison helper used by automation tests and future UI previews. */
	static void FindChangedFiles(
		const TMap<FString, FString>& Expected,
		const TMap<FString, FString>& Current,
		TArray<FString>& OutChangedFiles);
};

/** Game-thread state machine: pumps a hidden commandlet without blocking Slate or touching UObjects on workers. */
class NKMLOCALIZATIONEDITOR_API FNKMLocalizationPipelineTask
{
public:
	FNKMLocalizationPipelineTask(const FString& Mode, bool bForcePOOverwrite, const TArray<FString>& CultureSubset = {});
	~FNKMLocalizationPipelineTask();
	void Advance();
	bool IsFinished() const;
	FString GetLiveStatus() const;
	const FNKMLocalizationResult& GetResult() const;
	const FNKMLocalizationPipelineReport& GetReport() const;
	bool ForwardFileWrites(FNKMLocalizationPublishTransaction& Parent, FString& Error) const;
private:
	struct FImpl;
	TUniquePtr<FImpl> Impl;
};

class NKMLOCALIZATIONEDITOR_API FNKMLocalizationPipelineRunner
{
public:
	static bool CaptureArtifacts(FNKMLocalizationPublishTransaction& Publication, FNKMLocalizationResult& Result, bool bGuardExternalChanges = false);
	static bool RecordArtifactWrites(FNKMLocalizationPublishTransaction& Publication, const FString& Stage, FNKMLocalizationResult& Result);
	static FString GetConfigurationSignature();
	/** Missing both archive and PO is new only if this culture was never recorded in the ledger. */
	static bool GetExistingCultures(TArray<FString>& ExistingCultures, FNKMLocalizationResult& Result);
	static bool Run(
		const FString& Mode,
		bool bForcePOOverwrite,
		FNKMLocalizationResult& Result,
		FNKMLocalizationPipelineReport& Report,
		FNKMLocalizationPublishTransaction* Parent = nullptr);

	static bool WriteReport(
		const FString& ReportPath,
		const FNKMLocalizationPipelineReport& Report,
		const FNKMLocalizationResult& Result);

	/** Reads the authoritative culture list configured for the current localization target. */
	static TArray<FString> GetCultures();
};
