#include "TerDialogueCompileCommandlet.h"

#include "Misc/Parse.h"
#include "TerDialogueCompiler.h"
#include "TerDialogueEditorSettings.h"
#include "TerDialogueLocalizationAdapter.h"
#include "NKMLocalizationPublishTransaction.h"

UTerDialogueCompileCommandlet::UTerDialogueCompileCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UTerDialogueCompileCommandlet::Main(const FString& Params)
{
	FString RuleSetPath;
	FParse::Value(*Params, TEXT("RuleSet="), RuleSetPath);
	if (RuleSetPath.IsEmpty())
	{
		RuleSetPath = GetDefault<UTerDialogueEditorSettings>()->RuleSetFile.FilePath;
	}

	FTerDialogueRuleSet RuleSet;
	FString Error;
	if (!FTerDialogueCompiler::LoadRuleSet(RuleSetPath, RuleSet, Error))
	{
		UE_LOG(LogTemp, Error, TEXT("Dialogue RuleSet failed: %s"), *Error);
		return 1;
	}

	TArray<FTerDialogueCompileOutput> Outputs;
	FNKMLocalizationPublishTransaction Publication;
	if (!FTerDialogueCompiler::CompileRuleSet(RuleSet, Outputs, Error, &Publication))
	{
		for (const FTerDialogueCompileOutput& Output : Outputs)
		{
			if (Output.Result == ETerDialogueCompileResult::Failed)
			{
				UE_LOG(LogTemp, Error, TEXT("Dialogue compile failed [%s]: %s"),
					*Output.SourcePath, *Output.Error);
			}
		}
		UE_LOG(LogTemp, Error, TEXT("%s"), *Error);
		return 1;
	}

	const bool bSyncStringTableAssets = !FParse::Param(*Params, TEXT("NoStringTableSync"));
	if (!FTerDialogueLocalizationAdapter::Sync(
		RuleSet, Outputs, bSyncStringTableAssets, Error, &Publication))
	{
		UE_LOG(LogTemp, Error, TEXT("Dialogue localization sync failed: %s"), *Error);
		return 1;
	}

	int32 CompiledCount = 0;
	if (!Publication.Commit(&Error)) { UE_LOG(LogTemp, Error, TEXT("Dialogue publication failed: %s"), *Error); return 1; }
	int32 UpToDateCount = 0;
	for (const FTerDialogueCompileOutput& Output : Outputs)
	{
		if (Output.Result == ETerDialogueCompileResult::Succeeded)
		{
			++CompiledCount;
		}
		else if (Output.Result == ETerDialogueCompileResult::UpToDate)
		{
			++UpToDateCount;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("Dialogue compile completed: compiled=%d up-to-date=%d total=%d."),
		CompiledCount, UpToDateCount, Outputs.Num());
	return 0;
}
