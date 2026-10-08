#include "TerDialogueCompileCommandlet.h"

#include "Misc/Parse.h"
#include "TerDialogueCompiler.h"
#include "TerDialogueEditorSettings.h"
#include "TerDialogueLocalizationAdapter.h"
#include "NKMLocalizationPublishTransaction.h"
#include "TerDialogueMigration.h"
#include "TerDialoguePathSettings.h"
#include "TerDialogueProjectPaths.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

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
	const bool bMigration = FParse::Param(*Params, TEXT("MigrateSources"));
	const bool bApply = FParse::Param(*Params, TEXT("Apply"));
	FString ReportPath;
	TArray<FTerDialogueMigrationSource> Sources;
	auto WriteReport = [&]()
	{
		TSharedRef<FJsonObject> Report = MakeShared<FJsonObject>();
		Report->SetBoolField(TEXT("applied"), bApply);
		Report->SetNumberField(TEXT("schemaVersion"), UTerDialogueScriptDataAsset::SupportedSchemaVersion);
		Report->SetStringField(TEXT("recoveryJournal"), Publication.GetJournalPath());
		Report->SetStringField(TEXT("checkpointPolicy"), TEXT("Older checkpoint versions require explicit restart; no automatic conversion."));
		TArray<TSharedPtr<FJsonValue>> Rows;
		for (const auto& Source : Sources)
		{
			TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
			Row->SetStringField(TEXT("source"), Source.Path);
			Row->SetStringField(TEXT("dialogueId"), Source.DialogueId.ToString());
			Row->SetStringField(TEXT("asset"), Source.AssetPath);
			Row->SetStringField(TEXT("beforeHash"), Source.BeforeHash);
			Row->SetNumberField(TEXT("beforeVersion"), Source.BeforeVersion);
			Rows.Add(MakeShared<FJsonValueObject>(Row));
		}
		Report->SetArrayField(TEXT("sources"), Rows);
		FString Json;
		return FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json))
			&& IFileManager::Get().MakeDirectory(*FPaths::GetPath(ReportPath), true)
			&& FFileHelper::SaveStringToFile(Json, *ReportPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	};
	if (bApply && !bMigration)
	{
		UE_LOG(LogTemp, Error, TEXT("Apply requires MigrateSources.")); return 1;
	}
	if (bMigration)
	{
		FParse::Value(*Params, TEXT("MigrationReport="), ReportPath);
		if (ReportPath.IsEmpty()) ReportPath = TEXT("Saved/DialogueMigration/Audit.json");
		ReportPath = TerDialogueProjectPaths::Resolve(ReportPath);
		if (!FPaths::IsUnderDirectory(ReportPath, TerDialogueProjectPaths::Resolve(TEXT("Saved/DialogueMigration"))))
		{ UE_LOG(LogTemp, Error, TEXT("Migration report must be under Saved/DialogueMigration.")); return 1; }
		if ((bApply && !Publication.Begin(Error))
			|| !TerDialoguePathSettings::CheckInventory(RuleSet, RuleSetPath, false, Error)
			|| !TerDialogueMigration::Plan(RuleSet, Sources, Error))
		{ UE_LOG(LogTemp, Error, TEXT("Migration preflight failed: %s"), *Error); return 1; }
		if (!bApply)
		{
			if (!WriteReport()) { UE_LOG(LogTemp, Error, TEXT("Could not save migration audit.")); return 1; }
			UE_LOG(LogTemp, Display, TEXT("Migration dry run: %d sources, no originals or assets changed. Report: %s"), Sources.Num(), *ReportPath);
			return 0;
		}
		if (!TerDialogueMigration::Apply(Sources, Publication, Error))
		{ UE_LOG(LogTemp, Error, TEXT("Migration failed: %s"), *Error); return 1; }
	}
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
	if (bMigration && (!Publication.CaptureFile(ReportPath, Error) || !WriteReport() || !Publication.RecordFileWrite(ReportPath, Error)))
	{ UE_LOG(LogTemp, Error, TEXT("Migration report failed; rolling back: %s"), *Error); return 1; }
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
