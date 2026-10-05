#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationPipelineRunner.h"
#include "NKMLocalizationTextIndex.h"
#include "NKMLocalizationPublishTransaction.h"

class NKMLOCALIZATIONEDITOR_API FNKMLocalizationOneClickPipelineTask
{
public:
	explicit FNKMLocalizationOneClickPipelineTask(bool bInForcePOOverwrite);
	~FNKMLocalizationOneClickPipelineTask();

	void Advance();
	void RequestCancel() { bCancelRequested = true; }
	bool IsFinished() const { return bFinished; }
	bool WasSuccessful() const { return bSucceeded; }
	int32 GetCompletedStepCount() const { return CompletedStepCount; }
	float GetProgressFraction() const;
	FString GetCurrentStageName() const;
	const FNKMLocalizationResult& GetResult() const { return Result; }
	const FNKMLocalizationPipelineReport& GetReport() const { return Report; }
	const FNKMLocalizationTextIndex& GetIndex() const { return Index; }

	static int32 GetTotalStepCount();
	static FString GetStageName(int32 StepIndex);
	static float CalculateProgressFraction(int32 CompletedSteps);
	static bool IsRunning();

private:
	bool ExecuteCurrentStep();
	void Finish(bool bInSucceeded);

	bool bForcePOOverwrite = false;
	bool bFinished = false;
	bool bSucceeded = false;
	bool bCancelRequested = false;
	bool bHasCompleteArtifacts = false;
	int32 CompletedStepCount = 0;
	FString LastStageName;
	FString ConfigurationSignature;
	TArray<FString> ExistingCultures;
	FNKMLocalizationResult Result;
	FNKMLocalizationPipelineReport Report;
	FNKMLocalizationTextIndex Index;
	FNKMLocalizationPublishTransaction Publication;
	TUniquePtr<FNKMLocalizationPipelineTask> ActiveStage;
};

class NKMLOCALIZATIONEDITOR_API FNKMLocalizationOneClickPipeline
{
public:
	/**
	 * Validates/indexes all sources, merges and syncs String Tables, preserves existing PO edits,
	 * then gathers, exports, imports, compiles, verifies, and refreshes the index.
	 */
	static bool Run(
		bool bForcePOOverwrite,
		FNKMLocalizationResult& Result,
		FNKMLocalizationPipelineReport& Report,
		FNKMLocalizationTextIndex& OutIndex);
};
