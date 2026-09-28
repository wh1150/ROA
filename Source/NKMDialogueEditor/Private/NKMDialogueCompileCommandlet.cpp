#include "NKMDialogueCompileCommandlet.h"

#include "Misc/Parse.h"
#include "NKMDialogueCompiler.h"
#include "NKMDialogueEditorSettings.h"
#include "NKMDialogueLocalizationAdapter.h"

UNKMDialogueCompileCommandlet::UNKMDialogueCompileCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UNKMDialogueCompileCommandlet::Main(const FString& Params)
{
	FString RuleSetPath;
	FParse::Value(*Params, TEXT("RuleSet="), RuleSetPath);
	if (RuleSetPath.IsEmpty())
	{
		RuleSetPath = GetDefault<UNKMDialogueEditorSettings>()->RuleSetFile.FilePath;
	}

	FNKMDialogueRuleSet RuleSet;
	FString Error;
	if (!FNKMDialogueCompiler::LoadRuleSet(RuleSetPath, RuleSet, Error))
	{
		UE_LOG(LogTemp, Error, TEXT("Dialogue RuleSet failed: %s"), *Error);
		return 1;
	}

	TArray<FNKMDialogueCompileOutput> Outputs;
	if (!FNKMDialogueCompiler::CompileRuleSet(RuleSet, Outputs, Error))
	{
		for (const FNKMDialogueCompileOutput& Output : Outputs)
		{
			if (Output.Result == ENKMDialogueCompileResult::Failed)
			{
				UE_LOG(LogTemp, Error, TEXT("Dialogue compile failed [%s]: %s"),
					*Output.SourcePath, *Output.Error);
			}
		}
		UE_LOG(LogTemp, Error, TEXT("%s"), *Error);
		return 1;
	}

	const bool bSyncStringTableAssets = !FParse::Param(*Params, TEXT("NoStringTableSync"));
	if (!FNKMDialogueLocalizationAdapter::Sync(
		RuleSet, Outputs, bSyncStringTableAssets, Error))
	{
		UE_LOG(LogTemp, Error, TEXT("Dialogue localization sync failed: %s"), *Error);
		return 1;
	}

	int32 CompiledCount = 0;
	int32 UpToDateCount = 0;
	for (const FNKMDialogueCompileOutput& Output : Outputs)
	{
		if (Output.Result == ENKMDialogueCompileResult::Succeeded)
		{
			++CompiledCount;
		}
		else if (Output.Result == ENKMDialogueCompileResult::UpToDate)
		{
			++UpToDateCount;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("Dialogue compile completed: compiled=%d up-to-date=%d total=%d."),
		CompiledCount, UpToDateCount, Outputs.Num());
	return 0;
}
