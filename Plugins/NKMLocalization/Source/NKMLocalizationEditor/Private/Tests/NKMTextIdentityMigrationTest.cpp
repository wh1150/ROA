#if WITH_DEV_AUTOMATION_TESTS

#include "NKMTextIdentityMigration.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMTextIdentityMigrationTest,
	"NKM.Localization.Migration.PreservesTranslationsAndFuzzy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMTextIdentityMigrationTest::RunTest(const FString& Parameters)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir())
		/ TEXT("NKMLocalization/Tests") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	IFileManager::Get().MakeDirectory(*Root, true);
	const FString POPath = Root / TEXT("Test.po");
	const FString ArchivePath = Root / TEXT("Test.archive");
	const FString PO = TEXT("msgid \"\"\nmsgstr \"\"\n\n#, fuzzy\n# Translator comment\nmsgctxt \"Ter.Dialogue,Text.0123456789ABCDEF0123456789ABCDEF\"\nmsgid \"Hello\"\nmsgstr \"Bonjour\"\n");
	const FString Archive = TEXT(R"JSON({"FormatVersion":2,"Namespace":"","Subnamespaces":[{"Namespace":"Ter","Subnamespaces":[{"Namespace":"Dialogue","Children":[{"Key":"Text.0123456789ABCDEF0123456789ABCDEF","Source":{"Text":"Hello"},"Translation":{"Text":"Bonjour"}}]}]}]})JSON");
	FFileHelper::SaveStringToFile(PO, *POPath);
	FFileHelper::SaveStringToFile(Archive, *ArchivePath);
	const FString ManifestPath = Root / TEXT("Test.manifest");
	FFileHelper::SaveStringToFile(TEXT(R"JSON({"FormatVersion":1,"Namespace":"","Subnamespaces":[{"Namespace":"Ter","Subnamespaces":[{"Namespace":"Dialogue","Children":[{"Source":{"Text":"Hello"},"Keys":[{"Key":"Text.0123456789ABCDEF0123456789ABCDEF","Path":"Fixture"}]}]}]}]})JSON"), *ManifestPath);
	TArray<FNKMTextIdentityRedirect> Redirects{{TEXT("Ter.Dialogue"), TEXT("Text.0123456789ABCDEF0123456789ABCDEF"),
		TEXT("Ter.UIWidgets"), TEXT("Widget.G0123456789ABCDEF0123456789ABCDEF.Text"), TEXT("Hello")}};
	TArray<FNKMLocalizationFileChange> Changes;
	FString Error;
	TestTrue(TEXT("Translation migration plans without writing"), FNKMTextIdentityMigration::Plan(Root, Redirects, Changes, Error));
	TestEqual(TEXT("PO, archive and manifest planned"), Changes.Num(), 3);
	FString Original;
	FFileHelper::LoadFileToString(Original, *POPath);
	TestEqual(TEXT("Preview leaves PO untouched"), Original, PO);
	FString Backups;
	TestTrue(TEXT("Apply succeeds"), FNKMTextIdentityMigration::Apply(Changes, Backups, Error));
	FString Migrated;
	FFileHelper::LoadFileToString(Migrated, *POPath);
	TestTrue(TEXT("Original identity retained"), Migrated.Contains(TEXT("Ter.Dialogue,Text.0123456789ABCDEF0123456789ABCDEF")));
	TestTrue(TEXT("New identity has translation"), Migrated.Contains(TEXT("Ter.UIWidgets,Widget.G0123456789ABCDEF0123456789ABCDEF.Text")));
	TestTrue(TEXT("Translation and fuzzy survive"), Migrated.Contains(TEXT("#, fuzzy")) && Migrated.Contains(TEXT("Bonjour")));
	FFileHelper::LoadFileToString(Migrated, *ArchivePath);
	TestTrue(TEXT("Archive translation copied to new namespace"), Migrated.Contains(TEXT("UIWidgets")) && Migrated.Contains(TEXT("Bonjour")));
	FFileHelper::LoadFileToString(Migrated, *ManifestPath);
	TestTrue(TEXT("Manifest registers new identity before Import can trim archive"), Migrated.Contains(TEXT("UIWidgets")) && Migrated.Contains(TEXT("Widget.G0123456789ABCDEF0123456789ABCDEF.Text")));
	Changes.Reset();
	TestTrue(TEXT("Repeat plan succeeds"), FNKMTextIdentityMigration::Plan(Root, Redirects, Changes, Error));
	TestEqual(TEXT("Repeat is idempotent"), Changes.Num(), 0);
	TArray<FNKMLocalizationFileChange> StaleChanges{{POPath, PO, TEXT("Should not overwrite")}};
	TestFalse(TEXT("External changes reject stale plan"), FNKMTextIdentityMigration::Apply(StaleChanges, Backups, Error));
	return true;
}

#endif
