#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NKMLocalizationPublishTransaction.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationSourceWriter.h"
#include "NKMLocalizationSourceReader.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "TerDialogueCompiler.h"
#include "TerDialogueLocalizationAdapter.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialoguePublicationTest, "Ter.Dialogue.Hardening.PublicationAndOwnership",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialoguePublicationTest::RunTest(const FString& Parameters)
{
	FTerDialogueRuleSet Rules;
	FString Error;
	if (!FTerDialogueCompiler::LoadRuleSet(TEXT("Config/Dialogue/DialogueRules.json"), Rules, Error) || Rules.Rules.IsEmpty()) { AddError(Error); return false; }
	Rules.Rules.SetNum(1);
	const FString Guid = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("Automation/DialoguePublication") / Guid;
	FTerDialogueRule& Rule = Rules.Rules[0];
	Rule.SourceRoot = Root;
	Rule.OutputAssetRoot = TEXT("/Game/__TerDialogueAutomation/") + Guid;
	Rule.LocalizationSourcePath = Root / TEXT("Localization.json");
	Rule.IncludePattern = TEXT("*.dialogue.json");
	IFileManager::Get().MakeDirectory(*Root, true);
	const FString SourcePath = Root / TEXT("Test.dialogue.json");
	FString Json;
	TestTrue(TEXT("Starter source created"), FTerDialogueCompiler::BuildStarterSource(TEXT("Audit.Save"), Json, Error));
	FFileHelper::SaveStringToFile(Json, *SourcePath);
	FTerDialogueCompileOutput First = FTerDialogueCompiler::CompileFile(Rule, SourcePath);
	if (!TestEqual(TEXT("Initial package saved"), First.Result, ETerDialogueCompileResult::Succeeded)) { AddError(First.Error); return false; }
	UTerDialogueScriptDataAsset* Asset = LoadObject<UTerDialogueScriptDataAsset>(nullptr, *First.GeneratedAssetPath);
	const FString Filename = FPackageName::LongPackageNameToFilename(FPackageName::ObjectPathToPackageName(First.GeneratedAssetPath), FPackageName::GetAssetPackageExtension());
	TArray<uint8> Before, After;
	FFileHelper::LoadFileToArray(Before, *Filename);
	FFileHelper::SaveStringToFile(Json.Replace(TEXT("Audit.Save"), TEXT("Audit.Changed")), *SourcePath);
	FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*Filename, true);
	const FTerDialogueCompileOutput Failed = FTerDialogueCompiler::CompileFile(Rule, SourcePath);
	TestEqual(TEXT("Read-only save rejected"), Failed.Result, ETerDialogueCompileResult::Failed);
	TestEqual(TEXT("Failed compile did not publish a new hash in memory"), Asset->GeneratedSourceHash, First.SourceHash);
	TestFalse(TEXT("Failed compile preserved original clean state"), Asset->GetPackage()->IsDirty());
	FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*Filename, false);
	{
		FNKMLocalizationPublishTransaction Publication;
		FTerDialogueCompileOutput Changed = FTerDialogueCompiler::CompileFile(Rule, SourcePath, &Publication);
		TestEqual(TEXT("Changed package can be saved"), Changed.Result, ETerDialogueCompileResult::Succeeded);
		FFileHelper::SaveStringToFile(TEXT("invalid existing localization JSON"), *Rule.LocalizationSourcePath);
		TestFalse(TEXT("Downstream localization failure aborts publication"), FTerDialogueLocalizationAdapter::Sync(Rules, {Changed}, false, Error, &Publication));
	}
	FFileHelper::LoadFileToArray(After, *Filename);
	TestTrue(TEXT("Downstream failure restores original package disk bytes"), Before == After);
	TestEqual(TEXT("Downstream failure restores original in-memory compiler hash"), Asset->GeneratedSourceHash, First.SourceHash);
	TestEqual(TEXT("Retry compiles rather than reporting false UpToDate"), FTerDialogueCompiler::CompileFile(Rule, SourcePath).Result, ETerDialogueCompileResult::Succeeded);
	FFileHelper::SaveStringToFile(Json.Replace(TEXT("Audit.Save"), TEXT("Audit.Changed")), *(Root / TEXT("Other.dialogue.json")));
	TArray<FTerDialogueCompileOutput> Outputs;
	TestFalse(TEXT("Duplicate DialogueId blocks the whole rule before any publication"), FTerDialogueCompiler::CompileRuleSet(Rules, Outputs, Error));
	TestTrue(TEXT("Ownership collision does not compile any source"), Outputs.IsEmpty());
	{
		UNKMLocalizationSettings* Settings = GetMutableDefault<UNKMLocalizationSettings>();
		TGuardValue<FString> TableRootGuard(Settings->StringTableAssetRoot.Path, Rule.OutputAssetRoot / TEXT("Tables"));
		TGuardValue<FString> SourceRootGuard(Settings->AuthoringSourceRoot.Path, Root / TEXT("Sources"));
		Rule.LocalizationSourcePath = Root / TEXT("Sources/Dialogue.json");
		const FString TablePackage = Settings->MakeConventionalTablePackagePath(Rule.LocalizationDomain);
		FNKMLocalizationDocument OtherDocument;
		OtherDocument.Target = Settings->LocalizationTargetName;
		OtherDocument.NativeCulture = Settings->NativeCulture;
		FNKMLocalizationTable& OtherTable = OtherDocument.Tables.AddDefaulted_GetRef();
		OtherTable.Id = Rule.LocalizationDomain.ToString();
		OtherTable.AssetPath = TablePackage;
		OtherTable.Entries.Add({TEXT("Other.Text"), TEXT("Other owner"), {}});
		FNKMLocalizationResult WriterResult;
		TestTrue(TEXT("Additional owner source created"), FNKMLocalizationSourceWriter::SaveStructuredJson(Root / TEXT("Sources/Other.json"), OtherDocument, WriterResult));
		FTerDialogueCompileOutput Output;
		Output.Result = ETerDialogueCompileResult::Succeeded;
		Output.RuleId = Rule.Id;
		Output.DialogueId = TEXT("Audit.Owner");
		Output.SourcePath = SourcePath;
		FTerDialogueLocalizationSourceRecord Record;
		Record.Domain = Rule.LocalizationDomain;
		Record.DialogueId = Output.DialogueId;
		Record.TextId = TEXT("Own.Text");
		Record.NodeId = TEXT("Line");
		Record.Source = TEXT("Own source");
		Output.LocalizationRecords.Add(Record);
		FTerDialogueLocalizationSourceRecord SpeakerName;
		SpeakerName.Domain = Rule.LocalizationDomain;
		SpeakerName.TextId = TEXT("Speaker.Shared.DisplayName");
		SpeakerName.Source = TEXT("Speaker.Shared");
		SpeakerName.SpeakerId = TEXT("Speaker.Shared");
		SpeakerName.bSpeakerDisplayName = true;
		Output.LocalizationRecords.Add(SpeakerName);
		FNKMLocalizationPublishTransaction Publication;
		Error.Reset();
		if (!TestTrue(TEXT("Dialogue sync merges additional source owners"), FTerDialogueLocalizationAdapter::Sync(Rules, {Output}, true, Error, &Publication))) { AddError(Error); }
		UStringTable* Table = LoadObject<UStringTable>(nullptr, *Settings->MakeConventionalTableObjectPath(Rule.LocalizationDomain));
		if (TestNotNull(TEXT("Merged table generated"), Table))
		{
			FString Text;
			TestTrue(TEXT("Another source's key preserved"), Table->GetStringTable()->GetSourceString(TEXT("Other.Text"), Text));
			TestTrue(TEXT("Dialogue key published"), Table->GetStringTable()->GetSourceString(TEXT("Own.Text"), Text));
			TestTrue(TEXT("Automatic speaker display name has a source"), Table->GetStringTable()->GetSourceString(TEXT("Speaker.Shared.DisplayName"), Text));
		}
		FNKMLocalizationDocument NameDocument;
		FNKMLocalizationResult NameResult;
		TestTrue(TEXT("Speaker localization document loads"), FNKMLocalizationSourceReader::LoadFile(Rule.LocalizationSourcePath, {}, NameDocument, NameResult));
		for (auto& Entry : NameDocument.Tables[0].Entries)
		{
			if (Entry.Key == TEXT("Speaker.Shared.DisplayName"))
			{
				TestFalse(TEXT("Shared name has no per-Dialogue owner"), Entry.MetaData.Contains(TEXT("DialogueId")));
				Entry.SourceString = TEXT("Authored speaker name");
			}
		}
		TestTrue(TEXT("Speaker name can be authored independently"), FNKMLocalizationSourceWriter::SaveStructuredJson(Rule.LocalizationSourcePath, NameDocument, NameResult));
		TestTrue(TEXT("Recompiling does not overwrite an authored shared name"), FTerDialogueLocalizationAdapter::Sync(Rules, {Output}, true, Error, &Publication));
		if (Table)
		{
			FString Name;
			Table->GetStringTable()->GetSourceString(TEXT("Speaker.Shared.DisplayName"), Name);
			TestEqual(TEXT("Authored name retained"), Name, FString(TEXT("Authored speaker name")));
		}
		Output.DialogueId = TEXT("Audit.DifferentOwner");
		Output.LocalizationRecords[0].DialogueId = Output.DialogueId;
		TestFalse(TEXT("Different Dialogue cannot steal an existing key"), FTerDialogueLocalizationAdapter::Sync(Rules, {Output}, false, Error, &Publication));
	}
	Asset->ClearFlags(RF_Public | RF_Standalone);
	// Exact GUID-scoped fixture directories only.
	IFileManager::Get().DeleteDirectory(*FPaths::GetPath(Filename), false, true);
	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}
#endif
