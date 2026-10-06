#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TerDialogueCompiler.h"
#include "TerDialogueLocalizationAdapter.h"
#include "NKMLocalizationSourceReader.h"
#include "NKMLocalizationSourceWriter.h"
#include "NKMLocalizationValidator.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueAuthoringInitializationTest,
	"Ter.Dialogue.Editor.AuthoringInitialization", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueAuthoringInitializationTest::RunTest(const FString& Parameters)
{
	FTerDialogueRuleSet Rules;
	FString Error;
	if (!TestTrue(TEXT("Loads project rule"), FTerDialogueCompiler::LoadRuleSet(
		TEXT("Config/Dialogue/DialogueRules.json"), Rules, Error)) || Rules.Rules.IsEmpty()) return false;
	Rules.Rules.SetNum(1);
	const FString TestRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir())
		/ TEXT("Automation/DialogueInitialization") / FGuid::NewGuid().ToString();
	Rules.Rules[0].LocalizationSourcePath = TestRoot / TEXT("Source/Dialogue.json");
	const FString Source = TEXT("{\"schemaVersion\":5,\"dialogueId\":\"Initialization\",\"entryNodeId\":\"Entry\",\"nodes\":[")
		TEXT("{\"nodeId\":\"Entry\",\"type\":\"Entry\",\"next\":\"Line\"},")
		TEXT("{\"nodeId\":\"Line\",\"type\":\"Line\",\"speakerId\":\"Guide\",\"text\":{\"textId\":\"Node.Line.Text\",\"source\":\"Hello\"},\"next\":\"End\"},")
		TEXT("{\"nodeId\":\"End\",\"type\":\"End\"}]}");
	TStrongObjectPtr<UTerDialogueScriptDataAsset> Asset(NewObject<UTerDialogueScriptDataAsset>());
	TArray<FName> Speakers;
	TArray<FTerDialogueLocalizationSourceRecord> Records;
	TestTrue(TEXT("Root and Line presentation can both be omitted"),
		FTerDialogueCompiler::ParseSource(Source, Rules.Rules[0], *Asset, Speakers, Records, Error));
	TestFalse(TEXT("Omitted root style remains unset"), Asset->Presentation.StyleTag.IsValid());
	if (Asset->Nodes.Num() >= 2) TestFalse(TEXT("Omitted Line emotion remains unset"), Asset->Nodes[1].EmotionTag.IsValid());
	TArray<FTerDialogueCompileOutput> Outputs;
	FTerDialogueCompileOutput& Output = Outputs.AddDefaulted_GetRef();
	Output.Result = ETerDialogueCompileResult::Succeeded;
	Output.RuleId = Rules.Rules[0].Id;
	Output.DialogueId = Asset->DialogueId;
	Output.LocalizationRecords = Records;
	TestTrue(TEXT("First synchronization creates source document and directories"),
		FTerDialogueLocalizationAdapter::Sync(Rules, Outputs, false, Error));
	FNKMLocalizationDocument Document;
	FNKMLocalizationResult Result;
	TestTrue(TEXT("Created JSON can be loaded"), FNKMLocalizationSourceReader::LoadFile(
		Rules.Rules[0].LocalizationSourcePath, FNKMLocalizationSourceContext(), Document, Result));
	TestTrue(TEXT("Created JSON passes localization validation including table alias mapping"),
		FNKMLocalizationValidator::Validate(Document, Result));
	if (!Document.Tables.IsEmpty())
	{
		FNKMLocalizationEntry& Unrelated = Document.Tables[0].Entries.AddDefaulted_GetRef();
		Unrelated.Key = TEXT("Unrelated.Text");
		Unrelated.SourceString = TEXT("Preserve me");
		TestTrue(TEXT("Prepares existing source"), FNKMLocalizationSourceWriter::SaveStructuredJson(
			Rules.Rules[0].LocalizationSourcePath, Document, Result));
		if (!Output.LocalizationRecords.IsEmpty()) Output.LocalizationRecords[0].Source = TEXT("Updated");
		TestTrue(TEXT("Subsequent synchronization updates existing document"), FTerDialogueLocalizationAdapter::Sync(Rules, Outputs, false, Error));
		FNKMLocalizationSourceReader::LoadFile(Rules.Rules[0].LocalizationSourcePath, FNKMLocalizationSourceContext(), Document, Result);
		TestEqual(TEXT("Existing unrelated text is preserved"), Document.Tables[0].Entries.Num(), 2);
		const auto* Updated = Document.Tables[0].Entries.FindByPredicate([](const FNKMLocalizationEntry& Entry) { return Entry.Key == TEXT("Node.Line.Text"); });
		TestTrue(TEXT("Compiled text is updated"), Updated && Updated->SourceString == TEXT("Updated"));
	}
	FFileHelper::SaveStringToFile(TEXT("malformed json"), *Rules.Rules[0].LocalizationSourcePath);
	TestFalse(TEXT("Malformed existing document is not replaced by initialization"), FTerDialogueLocalizationAdapter::Sync(Rules, Outputs, false, Error));
	FString Existing;
	FFileHelper::LoadFileToString(Existing, *Rules.Rules[0].LocalizationSourcePath);
	TestEqual(TEXT("Malformed existing file remains unchanged"), Existing, FString(TEXT("malformed json")));
	Error.Reset();
	const FString Invalid = Source.Replace(TEXT("\"nodes\":"), TEXT("\"presentation\":{\"styleTag\":\"Ter.Unknown.Invalid\"},\"nodes\":"));
	TestFalse(TEXT("Supplied invalid presentation still fails"), FTerDialogueCompiler::ParseSource(
		Invalid, Rules.Rules[0], *Asset, Speakers, Records, Error));
	// Only remove this test's GUID-scoped temporary data.
	IFileManager::Get().DeleteDirectory(*TestRoot, false, true);
	return true;
}
#endif
