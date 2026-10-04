#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "TerDialoguePathSettings.h"
#include "TerDialogueProjectPaths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialoguePathResolutionTest,
	"Ter.Dialogue.Editor.PathResolution", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialoguePathResolutionTest::RunTest(const FString& Parameters)
{
	const FString Project = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	FString RelativeProject = Project;
	TestTrue(TEXT("Constructs an executable-relative project directory"),
		FPaths::MakePathRelativeTo(RelativeProject, FPlatformProcess::BaseDir()));
	TestTrue(TEXT("The simulated project directory is relative"), FPaths::IsRelative(RelativeProject));
	const FString Rule = TEXT("Config/Dialogue/DialogueRules.json");
	const FString LegacyResolved = FPaths::ConvertRelativePathToFull(RelativeProject, Rule);
	TestTrue(TEXT("Reproduces the legacy resolver leaving the result relative"), FPaths::IsRelative(LegacyResolved));
	const FString Resolved = TerDialogueProjectPaths::Resolve(Rule, RelativeProject);
	TestFalse(TEXT("Relative project base produces an absolute result"), FPaths::IsRelative(Resolved));
	TestEqual(TEXT("Relative and absolute project bases resolve to the same rule file"),
		Resolved, TerDialogueProjectPaths::Resolve(Rule, Project));
	TestEqual(TEXT("An already resolved file is not prefixed twice"),
		TerDialogueProjectPaths::Resolve(Resolved, RelativeProject), Resolved);
	TestEqual(TEXT("Empty path resolves the project root for containment checks"),
		TerDialogueProjectPaths::Resolve(TEXT(""), RelativeProject), TerDialogueProjectPaths::Resolve(TEXT(""), Project));
	TestEqual(TEXT("New JSON source directory also resolves identically"),
		TerDialogueProjectPaths::Resolve(TEXT("Content/Ter/Dialogue/Source"), RelativeProject),
		TerDialogueProjectPaths::Resolve(TEXT("Content/Ter/Dialogue/Source"), Project));
	FTerDialogueRuleSet Rules;
	FString Error;
	TestTrue(TEXT("Path Settings resolved RuleSet is accepted by the compiler"),
		FTerDialogueCompiler::LoadRuleSet(Resolved, Rules, Error));
	TestTrue(TEXT("Project-relative RuleSet remains supported without changing settings"),
		FTerDialogueCompiler::LoadRuleSet(Rule, Rules, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialoguePathMigrationTest,
	"Ter.Dialogue.Editor.PathMigration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialoguePathMigrationTest::RunTest(const FString& Parameters)
{
	const FString TestRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir())
		/ TEXT("Automation/DialoguePaths") / FGuid::NewGuid().ToString();
	const FString OldRoot = TestRoot / TEXT("Before");
	const FString NewRoot = TestRoot / TEXT("After");
	FTerDialogueRule Before;
	Before.Id = TEXT("Test");
	Before.SourceRoot = OldRoot;
	Before.IncludePattern = TEXT("*.dialogue.json");
	Before.OutputAssetRoot = TEXT("/Game/Ter/Dialogue/Scripts");
	Before.SpeakerAssetRoot = TEXT("/Game/Ter/Dialogue/Speakers");
	Before.LocalizationSourcePath = OldRoot / TEXT("Localization.json");
	FTerDialogueRule After = Before;
	After.SourceRoot = NewRoot;
	After.LocalizationSourcePath = NewRoot / TEXT("Localization.json");
	FString Error;
	TestTrue(TEXT("Initial setup accepts folders and JSON files that do not exist yet"),
		TerDialoguePathSettings::ValidateRelocation(Before, After, Error));
	IFileManager::Get().MakeDirectory(*OldRoot, true);
	IFileManager::Get().MakeDirectory(*NewRoot, true);
	TestTrue(TEXT("Initial setup accepts an empty destination folder"),
		TerDialoguePathSettings::ValidateRelocation(Before, After, Error));
	for (const TCHAR* Name : { TEXT("Intro.dialogue.json"), TEXT("Intro.dialogue.layout.json"), TEXT("Localization.json") })
	{
		FFileHelper::SaveStringToFile(TEXT("{}"), *(OldRoot / Name));
	}
	TestFalse(TEXT("Existing originals cannot be migrated to an empty destination"),
		TerDialoguePathSettings::ValidateRelocation(Before, After, Error));
	FFileHelper::SaveStringToFile(TEXT("{}"), *(NewRoot / TEXT("Intro.dialogue.json")));
	TestFalse(TEXT("Missing layout/localization blocks migration"), TerDialoguePathSettings::ValidateRelocation(Before, After, Error));
	FFileHelper::SaveStringToFile(TEXT("{}"), *(NewRoot / TEXT("Intro.dialogue.layout.json")));
	TestFalse(TEXT("Missing localization blocks migration"), TerDialoguePathSettings::ValidateRelocation(Before, After, Error));
	FFileHelper::SaveStringToFile(TEXT("{}"), *After.LocalizationSourcePath);
	TestTrue(TEXT("Complete destination is accepted"), TerDialoguePathSettings::ValidateRelocation(Before, After, Error));
	FTerDialogueRuleSet Rules;
	Rules.Rules.Add(Before);
	const FString InventoryRuleFile = TestRoot / TEXT("Rules.json");
	TestTrue(TEXT("Records portable inventory"), TerDialoguePathSettings::CheckInventory(Rules, InventoryRuleFile, true, Error));
	IFileManager::Get().Delete(*(OldRoot / TEXT("Intro.dialogue.layout.json")));
	TestFalse(TEXT("Inventory detects an original removed outside the editor"),
		TerDialoguePathSettings::CheckInventory(Rules, InventoryRuleFile, false, Error));
	Rules.Rules[0] = After;
	TestTrue(TEXT("Inventory follows the explicit new root"), TerDialoguePathSettings::CheckInventory(Rules, InventoryRuleFile, false, Error));
	TestTrue(TEXT("Authoring deletion forgets only the selected source"),
		TerDialoguePathSettings::ForgetSource(After, NewRoot / TEXT("Intro.dialogue.json"), InventoryRuleFile, Error));
	IFileManager::Get().Delete(*(NewRoot / TEXT("Intro.dialogue.json")));
	TestTrue(TEXT("Intentional deletion does not block path settings"), TerDialoguePathSettings::CheckInventory(Rules, InventoryRuleFile, false, Error));
	FFileHelper::SaveStringToFile(TEXT("{}"), *(NewRoot / TEXT("Intro.dialogue.json")));
	TestTrue(TEXT("Restoring a source records it again"), TerDialoguePathSettings::CheckInventory(Rules, InventoryRuleFile, true, Error));
	IFileManager::Get().Delete(*(NewRoot / TEXT("Intro.dialogue.json")));
	TestFalse(TEXT("Restored source is protected against accidental deletion"), TerDialoguePathSettings::CheckInventory(Rules, InventoryRuleFile, false, Error));
	After.SourceRoot = TEXT("../OutsideProject");
	TestFalse(TEXT("Outside-project destination is rejected"), TerDialoguePathSettings::ValidateRelocation(Before, After, Error));
	After = Before;
	After.OutputAssetRoot = TEXT("/Game/Invalid Path");
	TestFalse(TEXT("Invalid asset package root is rejected"), TerDialoguePathSettings::ValidateRelocation(Before, After, Error));
	// Delete only this test's GUID-scoped directory created above.
	IFileManager::Get().DeleteDirectory(*TestRoot, false, true);
	return true;
}
#endif
