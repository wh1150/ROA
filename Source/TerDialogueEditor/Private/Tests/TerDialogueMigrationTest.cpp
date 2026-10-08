#include "CoreMinimal.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "TerDialogueMigration.h"
#include "NKMLocalizationPublishTransaction.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "UObject/StrongObjectPtr.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameFeatureAction.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueMigrationTest, "Ter.Dialogue.Editor.Migration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueMigrationTest::RunTest(const FString& Parameters)
{
	FTerDialogueRuleSet Rules; FString Error;
	if (!TestTrue(TEXT("Load rules"), FTerDialogueCompiler::LoadRuleSet(TEXT("Config/Dialogue/DialogueRules.json"), Rules, Error))) return false;
	const FString Original = TEXT("{\"schemaVersion\":5,\"dialogueId\":\"Migration\",\"entryNodeId\":\"Entry\",\"editorNote\":\"retain\",\"nodes\":[")
		TEXT("{\"nodeId\":\"Entry\",\"type\":\"Entry\",\"next\":\"Line\"},")
		TEXT("{\"nodeId\":\"Line\",\"type\":\"Line\",\"speakerId\":\"Guide\",\"text\":{\"textId\":\"Node.Line.Text\",\"source\":\"Hello\"},\"next\":\"End\"},")
		TEXT("{\"nodeId\":\"End\",\"type\":\"End\"}]}");
	FString Upgraded; int32 Version = 0;
	if (!TestTrue(TEXT("Upgrade preserves parsed flow and text identities"), TerDialogueMigration::UpgradeSource(Original, Rules.Rules[0], Upgraded, Version, Error)))
	{ AddError(Error); return false; }
	TestEqual(TEXT("Old version recorded"), Version, 5);
	TestTrue(TEXT("Unknown metadata preserved"), Upgraded.Contains(TEXT("retain")));
	FString Second;
	TestTrue(TEXT("Current source accepted"), TerDialogueMigration::UpgradeSource(Upgraded, Rules.Rules[0], Second, Version, Error));
	TestEqual(TEXT("Idempotent exact serialization"), Second, Upgraded);
	TestFalse(TEXT("Unsupported source rejected"), TerDialogueMigration::UpgradeSource(Original.Replace(TEXT("schemaVersion\":5"), TEXT("schemaVersion\":99")), Rules.Rules[0], Second, Version, Error));

	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("Automation/DialogueMigration") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	const FString Path = Root / TEXT("Test.dialogue.json");
	FFileHelper::SaveStringToFile(Original, *Path);
	FTerDialogueMigrationSource Source; Source.Path = Path; Source.BeforeVersion = 5;
	Source.BeforeHash = FTerDialogueCompiler::ComputeSourceHash(Original); Source.UpgradedJson = Upgraded;
	{
		FNKMLocalizationPublishTransaction Publication;
		TestTrue(TEXT("Apply captures and writes original"), TerDialogueMigration::Apply({Source}, Publication, Error));
		TestTrue(TEXT("Rollback restores source after downstream failure"), Publication.Rollback(Error));
	}
	FString Restored; FFileHelper::LoadFileToString(Restored, *Path);
	TestEqual(TEXT("Exact original restored"), Restored, Original);
	FFileHelper::SaveStringToFile(TEXT("External modification"), *Path);
	{
		FNKMLocalizationPublishTransaction Publication;
		TestFalse(TEXT("Planning conflict blocks writes"), TerDialogueMigration::Apply({Source}, Publication, Error));
	}
	FFileHelper::LoadFileToString(Restored, *Path);
	TestEqual(TEXT("External modification preserved"), Restored, FString(TEXT("External modification")));
	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialoguePublishedMigrationTest, "Ter.Dialogue.Editor.PublishedMigration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialoguePublishedMigrationTest::RunTest(const FString& Parameters)
{
	FTerDialogueRuleSet Rules; FString Error;
	if (!TestTrue(TEXT("Load rules"), FTerDialogueCompiler::LoadRuleSet(TEXT("Config/Dialogue/DialogueRules.json"), Rules, Error))) return false;
	int32 Count = 0;
	for (const auto& Rule : Rules.Rules)
	{
		TArray<FString> Paths;
		if (!FTerDialogueCompiler::DiscoverSources(Rule, Paths, Error)) { AddError(Error); return false; }
		for (const FString& Path : Paths)
		{
			FString Json, AssetPath; TArray<FName> Speakers; TArray<FTerDialogueLocalizationSourceRecord> Texts;
			TStrongObjectPtr<UTerDialogueScriptDataAsset> Parsed(NewObject<UTerDialogueScriptDataAsset>());
			if (!FFileHelper::LoadFileToString(Json, *Path)
				|| !FTerDialogueCompiler::ParseSource(Json, Rule, *Parsed, Speakers, Texts, Error)
				|| !FTerDialogueCompiler::BuildOutputAssetPath(Rule, Path, AssetPath, Error)) { AddError(Path + TEXT(": ") + Error); return false; }
			UTerDialogueScriptDataAsset* Asset = LoadObject<UTerDialogueScriptDataAsset>(nullptr, *AssetPath);
			if (!TestNotNull(TEXT("Published script exists"), Asset)) continue;
			TestEqual(TEXT("Published schema is current"), Asset->SchemaVersion, UTerDialogueScriptDataAsset::SupportedSchemaVersion);
			TestEqual(TEXT("Published source hash matches original"), Asset->GeneratedSourceHash, FTerDialogueCompiler::ComputeSourceHash(Json));
			TestEqual(TEXT("Published compiler is current"), Asset->GeneratedCompilerVersion, FTerDialogueCompiler::CompilerVersion);
			TestEqual(TEXT("Dialogue identity unchanged"), Asset->DialogueId, Parsed->DialogueId);
			for (const auto& Record : Texts)
			{
				FName RuntimeId; FNKMTextRef Ref; Ref.TableId = Record.Domain; Ref.Key = Record.TextId.ToString();
				if (!TestTrue(TEXT("Published table alias resolves"), FNKMTextRef::ResolveTableId(Record.Domain, RuntimeId))) continue;
				UStringTable* Table = LoadObject<UStringTable>(nullptr, *RuntimeId.ToString());
				FString Source;
				TestTrue(TEXT("Published table contains unchanged original"), Table && Table->GetStringTable()->GetSourceString(Ref.Key, Source) && Source == Record.Source);
				FText Resolved;
				TestTrue(TEXT("Runtime find-only text reference resolves after preload"), Ref.TryResolve(Resolved));
			}
			++Count;
		}
	}
	TestTrue(TEXT("Registered originals checked"), Count > 0);
	UClass* ExperienceClass = LoadClass<UTerExperienceDefinition>(nullptr, TEXT("/Game/Ter/Experiences/B_UITestExperience.B_UITestExperience_C"));
	if (TestNotNull(TEXT("UI test Experience exists"), ExperienceClass))
	{
		const auto* Experience = Cast<UTerExperienceDefinition>(ExperienceClass->GetDefaultObject());
		TestTrue(TEXT("UI test has activation Actions"), !Experience->Actions.IsEmpty());
		for (const auto& Action : Experience->Actions)
		{ TestTrue(TEXT("UI activation Action is owned by runtime CDO, not editor Blueprint"), Action && Action->IsIn(Experience)); }
	}
	return true;
}
#endif
