#if WITH_DEV_AUTOMATION_TESTS

#include "NKMTextAuthoring.h"
#include "NKMLocalizationTextIndex.h"
#include "NKMLocalizationPathConfigurator.h"
#include "NKMLocalizationValidator.h"
#include "NKMLocalizationSourceWriter.h"
#include "NKMLocalizationSourceReader.h"
#include "NKMStringTableSynchronizer.h"
#include "NKMTextBindingCoverageValidator.h"
#include "NKMTextRef.h"
#include "NKMTextRefDataTableTestTypes.h"
#include "NKMTableMigration.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/DataTable.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformFileManager.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ConfigCacheIni.h"
#include "PortableObjectFormatDOM.h"
#include "UObject/SavePackage.h"
#include "UObject/MetaData.h"

namespace
{
	struct FFixturePackages
	{
		TArray<UObject*> Assets;
		~FFixturePackages()
		{
			for (UObject* Asset : Assets)
			{
				const FString Filename = FPackageName::LongPackageNameToFilename(Asset->GetPackage()->GetName(), FPackageName::GetAssetPackageExtension());
				if (!Asset->GetPackage()->GetName().StartsWith(TEXT("/Game/__NKMTextAuthoringTest_"))) { continue; }
				Asset->GetPackage()->SetDirtyFlag(false);
				IFileManager::Get().Delete(*Filename, false, false);
				FAssetRegistryModule::AssetDeleted(Asset);
			}
		}
	};
	bool SaveFixture(UObject* Asset)
	{
		const FString Filename = FPackageName::LongPackageNameToFilename(Asset->GetPackage()->GetName(), FPackageName::GetAssetPackageExtension());
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		FAssetRegistryModule::AssetCreated(Asset);
		return UPackage::SavePackage(Asset->GetPackage(), Asset, *Filename, Args);
	}
	FNKMLocalizationEntry* FindEntry(FNKMTextAuthoringSession& Session, const FName ID, const FName Field)
	{
		FString Key;
		UNKMLocalizationSettings::TryMakeBindingKey(Session.Profile, ID, Field, Key);
		return Session.Document.Tables[0].Entries.FindByPredicate([&](const auto& E) { return E.Key == Key; });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMManualIndexTest, "NKM.Localization.Authoring.ManualTablesAndIdentityOverlay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMManualIndexTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationTextIndex Index;
	FNKMLocalizationResult Result;
	TestTrue(TEXT("Empty document input is valid"), FNKMLocalizationTextIndexBuilder::BuildFromDocuments({}, Index, Result));
	FNKMLocalizationTable Manual{TEXT("UI.Manual"), TEXT("/Game/Manual"), {{TEXT("Button label"), TEXT("Play"), {}}}};
	TestTrue(TEXT("Manual keys need no JSON segmented-identifier validation"), FNKMLocalizationTextIndexBuilder::AddStringTable(Manual, Index, Result));
	TestEqual(TEXT("Manual indexed before PO exists"), Index.Entries.Num(), 1);
	TestTrue(TEXT("Manual entries never enter JSON sync"), FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(Index).Tables.IsEmpty());
	TestTrue(TEXT("PO overlays translation without reviving deleted identity"), FNKMLocalizationTextIndexBuilder::ApplyPortableObjectString(TEXT("en"),
		TEXT("msgid \"\"\nmsgstr \"\"\n\nmsgctxt \"UI.Manual,Button label\"\nmsgid \"Play\"\nmsgstr \"Start\"\n\nmsgctxt \"UI.Manual,Deleted\"\nmsgid \"Old\"\nmsgstr \"Old translation\"\n"), Index, Result, false));
	TestEqual(TEXT("Only current identities counted"), Index.Entries.Num(), 1);
	TestEqual(TEXT("Manual PO translation applies"), Index.Entries[0].Translations.FindByPredicate([](const auto& T) { return T.Culture == TEXT("en"); })->Translation, FString(TEXT("Start")));
	FNKMLocalizationResult Conflict;
	TestFalse(TEXT("Duplicate manual ownership rejected"), FNKMLocalizationTextIndexBuilder::AddStringTable(Manual, Index, Conflict));
	FNKMTextBindingProfile Profile;
	Profile.KeyPattern = TEXT("Item.{Id}.{Field}");
	Profile.bEncodeRecordIds = true;
	FString Key;
	TestTrue(TEXT("Numeric ID supported"), UNKMLocalizationSettings::TryMakeBindingKey(Profile, TEXT("1001"), TEXT("DisplayName"), Key));
	TestEqual(TEXT("Numeric segments safe"), Key, FString(TEXT("Item.R_1001.DisplayName")));
	UNKMLocalizationSettings::TryMakeBindingKey(Profile, FName(TEXT("아이템-1")), TEXT("DisplayName"), Key);
	TestTrue(TEXT("Non-ASCII encoding is valid"), FNKMLocalizationValidator::IsValidTextKey(Key));
	const FString Encoded = Key;
	UNKMLocalizationSettings::TryMakeBindingKey(Profile, FName(TEXT("아이템_1")), TEXT("DisplayName"), Key);
	TestTrue(TEXT("Special IDs never collide by lossy replacement"), Key != Encoded);
	Profile.bEncodeRecordIds = false;
	UNKMLocalizationSettings::TryMakeBindingKey(Profile, TEXT("1001"), TEXT("DisplayName"), Key);
	TestEqual(TEXT("Legacy profile keys unchanged"), Key, FString(TEXT("Item.1001.DisplayName")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMTableMigrationTest, "NKM.Localization.Migration.OwnershipAndBindingKeys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMTableMigrationTest::RunTest(const FString& Parameters)
{
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString PackageRoot = TEXT("/Game/__NKMTextAuthoringTest_") + Token;
	const FString SavedRoot = TEXT("Saved/NKMLocalization/Tests/TableMigration_") + Token;
	auto* Settings = GetMutableDefault<UNKMLocalizationSettings>();
	TGuardValue<FString> TableRoot(Settings->StringTableAssetRoot.Path, PackageRoot);
	TGuardValue<FString> SourceRoot(Settings->AuthoringSourceRoot.Path, SavedRoot / TEXT("Source"));
	TGuardValue<FString> TargetName(Settings->LocalizationTargetName, TEXT("MigrationFixture_") + Token);
	TGuardValue<TArray<FNKMTextBindingProfile>> Profiles(Settings->TextBindingProfiles, {});
	FFixturePackages Fixtures;
	auto* Records = NewObject<UDataTable>(CreatePackage(*(PackageRoot / TEXT("DT_Migration"))), TEXT("DT_Migration"), RF_Public | RF_Standalone);
	Records->RowStruct = FTableRowBase::StaticStruct(); Records->AddRow(TEXT("Alpha"), FTableRowBase()); Fixtures.Assets.Add(Records);
	if (!TestTrue(TEXT("Migration records saved"), SaveFixture(Records))) { return false; }
	FNKMTextBindingProfile Profile;
	Profile.ProfileName = TEXT("Migration"); Profile.TableId = *(Settings->TableIdPrefix + TEXT(".Migration"));
	Profile.RecordDataTable = FSoftObjectPath(Records); Profile.AuthoringSourceFile = TEXT("Original.json");
	Profile.KeyPattern = TEXT("Item.{Id}.{Field}");
	FNKMTextBindingField Field; Field.FieldName = TEXT("DisplayName"); Profile.Fields.Add(Field);
	Settings->TextBindingProfiles.Add(Profile);
	FNKMTextAuthoringSession Session; FNKMLocalizationResult Result;
	if (!TestTrue(TEXT("Migration authoring opens"), FNKMTextAuthoring::Open(Profile.ProfileName, Session, Result))) { return false; }
	FindEntry(Session, TEXT("Alpha"), TEXT("DisplayName"))->SourceString = TEXT("Hello"); FString Backup;
	if (!TestTrue(TEXT("Migration original publishes"), FNKMTextAuthoring::Publish(Session, Backup, Result))) { return false; }
	const FString Package = Settings->MakeConventionalTablePackagePath(Profile.TableId);
	auto* Table = LoadObject<UStringTable>(nullptr, *(Package + TEXT(".") + FPackageName::GetLongPackageAssetName(Package))); Fixtures.Assets.Add(Table);
	const FString POPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Settings->GetNormalizedLocalizationTargetRoot()) / TEXT("en") / (Settings->LocalizationTargetName + TEXT(".po"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(POPath), true);
	const FString PO = TEXT("msgid \"\"\nmsgstr \"\"\n\n#, fuzzy\n# Translator note\nmsgctxt \"") + Profile.TableId.ToString() + TEXT(",Item.Alpha.DisplayName\"\nmsgid \"Hello\"\nmsgstr \"Bonjour\"\n");
	FFileHelper::SaveStringToFile(PO, *POPath);
	const FString FixtureConfig = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), SavedRoot / TEXT("DefaultGame.ini"));
	// Never write the project's real configuration from automation.
	auto RedirectConfig = [&](FNKMTableMigrationPlan& Plan)
	{
		for (auto& File : Plan.Files)
		{ if (FPaths::IsSamePath(File.Path, Settings->GetDefaultConfigFilename())) { File.Path = FixtureConfig; FFileHelper::SaveStringToFile(File.Original, *FixtureConfig); } }
	};
	FNKMTableMigrationPlan Keys; FNKMLocalizationResult KeyResult;
	if (!TestTrue(TEXT("Key migration previews"), FNKMTableMigration::PlanKeys(Profile.ProfileName, TEXT("New.{Id}.{Field}"), true, Keys, KeyResult)))
	{ for (const auto& D : KeyResult.Diagnostics) { AddError(D.ToString()); } return false; }
	RedirectConfig(Keys);
	TestEqual(TEXT("Preview does not change live pattern"), Settings->TextBindingProfiles[0].KeyPattern, Profile.KeyPattern);
	TArray<uint8> BeforeSource, BeforeAsset; FFileHelper::LoadFileToArray(BeforeSource, *Session.SourcePath);
	const FString AssetFile = FPackageName::LongPackageNameToFilename(Package, FPackageName::GetAssetPackageExtension());
	FFileHelper::LoadFileToArray(BeforeAsset, *AssetFile);
	FNKMLocalizationResult Failure;
	TestFalse(TEXT("Injected failure after real sync rolls migration back"), FNKMTableMigration::ApplyWithSyncForTesting(Keys, Backup, Failure,
		[](const auto& Document, auto& R) { TArray<FNKMStringTableDiff> Diffs; FNKMStringTableSynchronizer::Sync(Document, Diffs, R); return false; }));
	TArray<uint8> Restored; FFileHelper::LoadFileToArray(Restored, *AssetFile); TestTrue(TEXT("Original table bytes restored"), Restored == BeforeAsset);
	FFileHelper::LoadFileToArray(Restored, *Session.SourcePath); TestTrue(TEXT("Original JSON bytes restored"), Restored == BeforeSource);
	FString Text; FFileHelper::LoadFileToString(Text, *POPath); TestEqual(TEXT("Original translated PO restored"), Text, PO);
	FString Source; TestFalse(TEXT("Failed new key removed from memory"), Table->GetStringTable()->GetSourceString(TEXT("New.R_Alpha.DisplayName"), Source));
	TestEqual(TEXT("Failed migration keeps runtime profile"), Settings->TextBindingProfiles[0].KeyPattern, Profile.KeyPattern);
	KeyResult = {}; TestTrue(TEXT("Retry previews"), FNKMTableMigration::PlanKeys(Profile.ProfileName, TEXT("New.{Id}.{Field}"), true, Keys, KeyResult)); RedirectConfig(Keys);
	TestTrue(TEXT("Key migration applies"), FNKMTableMigration::Apply(Keys, Backup, KeyResult));
	TestTrue(TEXT("Legacy key still resolves"), Table->GetStringTable()->GetSourceString(TEXT("Item.Alpha.DisplayName"), Source));
	TestTrue(TEXT("New key resolves"), Table->GetStringTable()->GetSourceString(TEXT("New.R_Alpha.DisplayName"), Source));
	TestEqual(TEXT("New key native source retained"), Source, FString(TEXT("Hello")));
	TestEqual(TEXT("Runtime profile now uses new rule"), Settings->TextBindingProfiles[0].KeyPattern, FString(TEXT("New.{Id}.{Field}")));
	FConfigFile PersistedConfig; PersistedConfig.Combine(FixtureConfig); TArray<FString> PersistedProfiles;
	PersistedConfig.GetArray(TEXT("/Script/NKMLocalization.NKMLocalizationSettings"), TEXT("TextBindingProfiles"), PersistedProfiles);
	TestEqual(TEXT("Persisted profile array reloads without duplicates"), PersistedProfiles.Num(), 1);
	TestTrue(TEXT("Reloaded configuration contains new key rule"), PersistedProfiles.ContainsByPredicate([](const auto& P) { return P.Contains(TEXT("New.{Id}.{Field}")); }));
	FNKMTableMigrationPlan Collision; FNKMLocalizationResult CollisionResult;
	TestFalse(TEXT("Existing legacy destination rejects reverse key collision"), FNKMTableMigration::PlanKeys(Profile.ProfileName, Profile.KeyPattern, false, Collision, CollisionResult));
	FFileHelper::LoadFileToString(Text, *POPath); TestTrue(TEXT("PO translation and fuzzy copied"), Text.Contains(TEXT("New.R_Alpha.DisplayName")) && Text.Contains(TEXT("Bonjour")) && Text.Contains(TEXT("#, fuzzy")));
	TestTrue(TEXT("Configured profile coverage passes with legacy aliases"), FNKMTextBindingCoverageValidator::ValidateConfiguredProfiles(KeyResult));
	FNKMTableMigrationPlan Release; FNKMLocalizationResult ReleaseResult;
	TestTrue(TEXT("Release JSON ownership previews"), FNKMTableMigration::PlanOwnership(Package, false, {}, Release, ReleaseResult)); RedirectConfig(Release);
	FNKMLocalizationResult ReleaseFailure;
	TestFalse(TEXT("Release failure restores deleted source"), FNKMTableMigration::ApplyWithSyncForTesting(Release, Backup, ReleaseFailure,
		[](const auto& Document, auto& R) { TArray<FNKMStringTableDiff> Diffs; FNKMStringTableSynchronizer::Sync(Document, Diffs, R); return false; }));
	TestTrue(TEXT("Deleted JSON restored after failed release"), FPaths::FileExists(Session.SourcePath));
	TestEqual(TEXT("Failed release keeps profile source"), Settings->TextBindingProfiles[0].AuthoringSourceFile, FString(TEXT("Original.json")));
	ReleaseResult = {}; TestTrue(TEXT("Release can be previewed again"), FNKMTableMigration::PlanOwnership(Package, false, {}, Release, ReleaseResult)); RedirectConfig(Release);
	TestTrue(TEXT("Release applies"), FNKMTableMigration::Apply(Release, Backup, ReleaseResult));
	TestFalse(TEXT("Sole source JSON removed with backup"), FPaths::FileExists(Session.SourcePath));
	TestTrue(TEXT("Profile detached from removed JSON"), Settings->TextBindingProfiles[0].AuthoringSourceFile.IsEmpty());
	TestEqual(TEXT("Standalone metadata set"), FString(Table->GetPackage()->GetMetaData().GetValue(Table, TEXT("NKM.Localization.Standalone"))), FString(TEXT("1")));
	TestTrue(TEXT("Generated ownership removed"), FString(Table->GetPackage()->GetMetaData().GetValue(Table, TEXT("NKM.Localization.SourceFiles"))).IsEmpty());
	FNKMLocalizationTextIndex Index; FNKMLocalizationResult IndexResult;
	TestTrue(TEXT("Standalone Build All index needs no JSON"), FNKMLocalizationTextIndexBuilder::Build(Index, IndexResult));
	FNKMTableMigrationPlan Adopt; FNKMLocalizationResult AdoptResult;
	TestTrue(TEXT("Round-trip adoption previews"), FNKMTableMigration::PlanOwnership(Package, true, TEXT("Adopted.json"), Adopt, AdoptResult)); RedirectConfig(Adopt);
	FNKMLocalizationResult AdoptFailure;
	TestFalse(TEXT("Adoption failure removes only the new source"), FNKMTableMigration::ApplyWithSyncForTesting(Adopt, Backup, AdoptFailure,
		[](const auto& Document, auto& R) { TArray<FNKMStringTableDiff> Diffs; FNKMStringTableSynchronizer::Sync(Document, Diffs, R); return false; }));
	TestTrue(TEXT("Failed adoption restores standalone marker"), FString(Table->GetPackage()->GetMetaData().GetValue(Table, TEXT("NKM.Localization.Standalone"))) == TEXT("1"));
	TestFalse(TEXT("Failed adoption leaves no new JSON"), FPaths::FileExists(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Settings->GetNormalizedAuthoringSourceRoot() / TEXT("Adopted.json"))));
	AdoptResult = {}; TestTrue(TEXT("Adoption can be previewed again"), FNKMTableMigration::PlanOwnership(Package, true, TEXT("Adopted.json"), Adopt, AdoptResult)); RedirectConfig(Adopt);
	TestTrue(TEXT("Round-trip adoption applies"), FNKMTableMigration::Apply(Adopt, Backup, AdoptResult));
	TestEqual(TEXT("Profile reattached to new JSON"), Settings->TextBindingProfiles[0].AuthoringSourceFile, FString(TEXT("Adopted.json")));
	TestTrue(TEXT("Standalone marker removed"), FString(Table->GetPackage()->GetMetaData().GetValue(Table, TEXT("NKM.Localization.Standalone"))).IsEmpty());
	TestTrue(TEXT("Restored ownership is indexable"), FNKMLocalizationTextIndexBuilder::Build(Index, IndexResult));
	FNKMLocalizationResult NoChange; TestFalse(TEXT("Repeat same key migration reports no change"), FNKMTableMigration::PlanKeys(Profile.ProfileName, TEXT("New.{Id}.{Field}"), true, Keys, NoChange));
	const FString AdoptedPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Settings->GetNormalizedAuthoringSourceRoot() / TEXT("Adopted.json"));
	FString AdoptedSnapshot; FFileHelper::LoadFileToString(AdoptedSnapshot, *AdoptedPath);
	FNKMTableMigrationPlan Concurrent; FNKMLocalizationResult ConcurrentResult;
	TestTrue(TEXT("Concurrent-edit migration previews"), FNKMTableMigration::PlanKeys(Profile.ProfileName, TEXT("Next.{Id}.{Field}"), true, Concurrent, ConcurrentResult)); RedirectConfig(Concurrent);
	const FString ExternalSource = AdoptedSnapshot + TEXT("\n\n");
	TestFalse(TEXT("Concurrent source edit during sync requires recovery"), FNKMTableMigration::ApplyWithSyncForTesting(Concurrent, Backup, ConcurrentResult,
		[&](const auto& Document, auto& R) { TArray<FNKMStringTableDiff> Diffs; FNKMStringTableSynchronizer::Sync(Document, Diffs, R); FFileHelper::SaveStringToFile(ExternalSource, *AdoptedPath); return false; }));
	FFileHelper::LoadFileToString(Text, *AdoptedPath); TestEqual(TEXT("External source edits are never overwritten by rollback"), Text, ExternalSource);
	TestTrue(TEXT("Incomplete recovery blocks another preview via dirty table"), Table->GetPackage()->IsDirty());
	TestTrue(TEXT("Incomplete recovery is explicitly diagnosed"), ConcurrentResult.Diagnostics.ContainsByPredicate([](const auto& D) { return D.Code == TEXT("NKMLOC_MIGRATION_RECOVERY_REQUIRED"); }));
	FFileHelper::SaveStringToFile(AdoptedSnapshot, *AdoptedPath); Table->GetPackage()->SetDirtyFlag(false);
	FNKMTableMigrationPlan Stale; FNKMLocalizationResult StaleResult;
	TestTrue(TEXT("Stale release preview"), FNKMTableMigration::PlanOwnership(Package, false, {}, Stale, StaleResult)); RedirectConfig(Stale);
	FFileHelper::LoadFileToString(Text, *AdoptedPath); FFileHelper::SaveStringToFile(Text + TEXT("\n"), *AdoptedPath);
	TestFalse(TEXT("External source edit rejects preview"), FNKMTableMigration::Apply(Stale, Backup, StaleResult));
	TestTrue(TEXT("External source retained"), FPaths::FileExists(AdoptedPath));
	FFileHelper::SaveStringToFile(Text, *AdoptedPath);
	FNKMLocalizationDocument Shared; FNKMLocalizationSourceContext Context;
	Context.Target = Settings->LocalizationTargetName; Context.NativeCulture = Settings->NativeCulture;
	FNKMLocalizationResult SharedResult;
	TestTrue(TEXT("Load shared-source fixture"), FNKMLocalizationSourceReader::LoadFile(AdoptedPath, Context, Shared, SharedResult));
	FNKMLocalizationTable Other;
	Other.Id = Settings->TableIdPrefix + TEXT(".Unrelated"); Other.AssetPath = Settings->MakeConventionalTablePackagePath(FName(*Other.Id));
	Other.Entries.Add({TEXT("Text.Unrelated"), TEXT("Keep unrelated table"), {}}); Shared.Tables.Add(Other);
	TestTrue(TEXT("Save two-table source fixture"), FNKMLocalizationSourceWriter::SaveStructuredJson(AdoptedPath, Shared, SharedResult));
	TestTrue(TEXT("Build two-table fixture"), FNKMLocalizationTextIndexBuilder::Build(Index, SharedResult));
	TArray<FNKMStringTableDiff> SharedDiffs;
	TestTrue(TEXT("Sync two-table fixture"), FNKMStringTableSynchronizer::Sync(FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(Index), SharedDiffs, SharedResult));
	Fixtures.Assets.Add(LoadObject<UStringTable>(nullptr, *(Other.AssetPath + TEXT(".") + FPackageName::GetLongPackageAssetName(Other.AssetPath))));
	TestTrue(TEXT("Shared-source release preview"), FNKMTableMigration::PlanOwnership(Package, false, {}, Release, SharedResult)); RedirectConfig(Release);
	TestTrue(TEXT("Shared-source release applies"), FNKMTableMigration::Apply(Release, Backup, SharedResult));
	TestTrue(TEXT("Shared JSON is not deleted"), FPaths::FileExists(AdoptedPath));
	Shared = {}; TestTrue(TEXT("Remaining source loads"), FNKMLocalizationSourceReader::LoadFile(AdoptedPath, Context, Shared, SharedResult));
	TestEqual(TEXT("Only selected table removed"), Shared.Tables.Num(), 1);
	TestEqual(TEXT("Unrelated table preserved"), Shared.Tables[0].Id, Other.Id);
	IFileManager::Get().Delete(*POPath, false, false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMSourceColumnImportTest, "NKM.Localization.Authoring.SourceColumnImport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMSourceColumnImportTest::RunTest(const FString& Parameters)
{
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Root = TEXT("/Game/__NKMTextAuthoringTest_") + Token;
	auto* Settings = GetMutableDefault<UNKMLocalizationSettings>();
	TGuardValue<FString> TableRoot(Settings->StringTableAssetRoot.Path, Root);
	TGuardValue<FString> SourceRoot(Settings->AuthoringSourceRoot.Path, TEXT("Saved/NKMLocalization/Tests/ColumnImport_") + Token);
	TGuardValue<TArray<FNKMTextBindingProfile>> Profiles(Settings->TextBindingProfiles, {});
	FFixturePackages Fixtures;
	auto* Records = NewObject<UDataTable>(CreatePackage(*(Root / TEXT("DT_Columns"))), TEXT("DT_Columns"), RF_Public | RF_Standalone);
	Records->RowStruct = FNKMSourceColumnTestRow::StaticStruct();
	FNKMSourceColumnTestRow Row;
	Row.RecordId = 1001; Row.SourceName = TEXT("Sword\n원문"); Row.SourceDescription = FText::FromString(TEXT("Native description"));
	Records->AddRow(TEXT("First"), Row);
	Row.RecordId = 1002; Row.SourceName = TEXT("Shield"); Row.SourceDescription = FText::GetEmpty();
	Records->AddRow(TEXT("Second"), Row);
	Fixtures.Assets.Add(Records);
	if (!TestTrue(TEXT("Column fixture saved"), SaveFixture(Records))) { return false; }
	FNKMTextBindingProfile Profile;
	Profile.ProfileName = TEXT("ColumnImport"); Profile.TableId = TEXT("ColumnImport");
	Profile.AuthoringSourceFile = TEXT("Columns.json"); Profile.bAllowUnpublishedSource = true;
	Profile.bEncodeRecordIds = true; Profile.RecordDataTable = FSoftObjectPath(Records); Profile.RecordIdProperty = TEXT("RecordId");
	FNKMTextBindingField Name; Name.FieldName = TEXT("DisplayName"); Profile.Fields.Add(Name);
	FNKMTextBindingField Description; Description.FieldName = TEXT("Description"); Description.bRequired = false; Profile.Fields.Add(Description);
	Settings->TextBindingProfiles.Add(Profile);
	FNKMTextAuthoringSession Session; FNKMLocalizationResult Result;
	if (!TestTrue(TEXT("Open column profile"), FNKMTextAuthoring::Open(Profile.ProfileName, Session, Result))) { return false; }
	FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString = TEXT("Authored sword");
	FindEntry(Session, TEXT("1002"), TEXT("Description"))->SourceString = TEXT("Keep description");
	const TMap<FName, FName> Columns{{TEXT("DisplayName"), TEXT("SourceName")}, {TEXT("Description"), TEXT("SourceDescription")}};
	int32 Changed = 0;
	TestTrue(TEXT("Fill empty import"), FNKMTextAuthoring::ImportSourceColumns(Session, Columns, false, Changed, Result));
	TestEqual(TEXT("Only empty nonblank cells imported"), Changed, 2);
	TestEqual(TEXT("Edited text is preserved by default"), FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString, FString(TEXT("Authored sword")));
	TestEqual(TEXT("Native FText source imported"), FindEntry(Session, TEXT("1001"), TEXT("Description"))->SourceString, FString(TEXT("Native description")));
	TestEqual(TEXT("Integer IDs used instead of RowName"), FindEntry(Session, TEXT("1002"), TEXT("DisplayName"))->SourceString, FString(TEXT("Shield")));
	TestFalse(TEXT("Import does not create source JSON"), FPaths::FileExists(Session.SourcePath));
	TestFalse(TEXT("Import does not create String Table"), FPackageName::DoesPackageExist(Settings->MakeConventionalTablePackagePath(Profile.TableId)));
	TestTrue(TEXT("Explicit overwrite import"), FNKMTextAuthoring::ImportSourceColumns(Session, Columns, true, Changed, Result));
	TestEqual(TEXT("Overwrite changes one text"), Changed, 1);
	TestEqual(TEXT("Unicode and multiline preserved"), FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString, FString(TEXT("Sword\n원문")));
	TestEqual(TEXT("Blank upstream cell never deletes text"), FindEntry(Session, TEXT("1002"), TEXT("Description"))->SourceString, FString(TEXT("Keep description")));
	TestTrue(TEXT("Repeated import is idempotent"), FNKMTextAuthoring::ImportSourceColumns(Session, Columns, true, Changed, Result));
	TestEqual(TEXT("Repeated import changes nothing"), Changed, 0);
	FNKMLocalizationResult BadColumn;
	TestFalse(TEXT("Nontext column rejected atomically"), FNKMTextAuthoring::ImportSourceColumns(Session, {{TEXT("DisplayName"), TEXT("RecordId")}}, true, Changed, BadColumn));
	TestEqual(TEXT("Invalid import keeps document"), FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString, FString(TEXT("Sword\n원문")));
	FNKMLocalizationResult MissingColumn;
	TestFalse(TEXT("Missing column rejected"), FNKMTextAuthoring::ImportSourceColumns(Session, {{TEXT("DisplayName"), TEXT("Missing")}}, true, Changed, MissingColumn));
	Records->MarkPackageDirty();
	FNKMLocalizationResult Dirty;
	TestFalse(TEXT("Unsaved DataTable rejected"), FNKMTextAuthoring::ImportSourceColumns(Session, Columns, false, Changed, Dirty));
	Records->GetPackage()->SetDirtyFlag(false);
	Records->RemoveRow(TEXT("Second"));
	TestTrue(TEXT("Save removed record fixture"), SaveFixture(Records));
	FNKMLocalizationResult Orphan;
	TestTrue(TEXT("Import refreshes IDs safely"), FNKMTextAuthoring::ImportSourceColumns(Session, Columns, false, Changed, Orphan));
	TestEqual(TEXT("Removed record no longer active"), Session.Records.Num(), 1);
	TestEqual(TEXT("Orphan text is retained"), FindEntry(Session, TEXT("1002"), TEXT("DisplayName"))->SourceString, FString(TEXT("Shield")));
	Row.RecordId = 1001;
	Records->AddRow(TEXT("Duplicate"), Row);
	TestTrue(TEXT("Save duplicate ID fixture"), SaveFixture(Records));
	FNKMLocalizationResult Duplicate;
	TestFalse(TEXT("Duplicate IDs reject import before editing"), FNKMTextAuthoring::ImportSourceColumns(Session, Columns, true, Changed, Duplicate));
	TestEqual(TEXT("Rejected duplicate import preserves text"), FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString, FString(TEXT("Sword\n원문")));
	Settings->TextBindingProfiles[0].RecordIdProperty = NAME_None;
	FNKMTextAuthoringSession RowNames; FNKMLocalizationResult RowResult;
	TestTrue(TEXT("RowName profile opens"), FNKMTextAuthoring::Open(Profile.ProfileName, RowNames, RowResult));
	TestTrue(TEXT("RowName import succeeds"), FNKMTextAuthoring::ImportSourceColumns(RowNames, Columns, false, Changed, RowResult));
	TestEqual(TEXT("RowName matches source row"), FindEntry(RowNames, TEXT("First"), TEXT("DisplayName"))->SourceString, FString(TEXT("Sword\n원문")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMProfileAuthoringTest, "NKM.Localization.Authoring.ProfileDraftPublishAndNativeGather",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMProfileAuthoringTest::RunTest(const FString& Parameters)
{
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString PackageRoot = TEXT("/Game/__NKMTextAuthoringTest_") + Token;
	const FString SavedRoot = TEXT("Saved/NKMLocalization/Tests/Authoring_") + Token;
	auto* Settings = GetMutableDefault<UNKMLocalizationSettings>();
	TGuardValue<FString> TableRoot(Settings->StringTableAssetRoot.Path, PackageRoot);
	TGuardValue<FString> SourceRoot(Settings->AuthoringSourceRoot.Path, SavedRoot / TEXT("Source"));
	TGuardValue<TArray<FNKMTextBindingProfile>> Profiles(Settings->TextBindingProfiles, {});
	FFixturePackages Fixtures;
	UDataTable* Records = NewObject<UDataTable>(CreatePackage(*(PackageRoot / TEXT("DT_Records"))), TEXT("DT_Records"), RF_Public | RF_Standalone);
	Records->RowStruct = FTableRowBase::StaticStruct();
	Records->AddRow(TEXT("1001"), FTableRowBase());
	Fixtures.Assets.Add(Records);
	TestTrue(TEXT("DataTable snapshot saved"), SaveFixture(Records));
	FNKMTextBindingProfile Profile;
	Profile.ProfileName = TEXT("AuthoringTest");
	Profile.TableId = *(Settings->TableIdPrefix.IsEmpty() ? TEXT("AuthoringTest") : Settings->TableIdPrefix + TEXT(".AuthoringTest"));
	Profile.KeyPattern = TEXT("Item.{Id}.{Field}");
	Profile.bEncodeRecordIds = true;
	Profile.RecordDataTable = FSoftObjectPath(Records);
	Profile.AuthoringSourceFile = TEXT("Items.json");
	Profile.bAllowUnpublishedSource = true;
	FNKMTextBindingField Name; Name.FieldName = TEXT("DisplayName"); Profile.Fields.Add(Name);
	FNKMTextBindingField Help; Help.FieldName = TEXT("HelpText"); Help.bRequired = false; Profile.Fields.Add(Help);
	Settings->TextBindingProfiles.Add(Profile);
	FNKMLocalizationResult Preflight;
	TestTrue(TEXT("Build All settings preflight accepts DataTable profiles"), FNKMLocalizationPathConfigurator::ValidateSettings(*Settings, Preflight));
	FNKMLocalizationResult DraftCoverage;
	TestTrue(TEXT("Unpublished profile does not block other channels"), FNKMTextBindingCoverageValidator::ValidateConfiguredProfiles(DraftCoverage));
	FNKMTextAuthoringSession Session;
	FNKMLocalizationResult Result;
	if (!TestTrue(TEXT("Open creates in-memory JSON without needing an existing file"), FNKMTextAuthoring::Open(Profile.ProfileName, Session, Result))) { return false; }
	TestEqual(TEXT("RowName provider supplies IDs"), Session.Records.Num(), 1);
	TestFalse(TEXT("Open does not publish empty JSON"), FPaths::FileExists(Session.SourcePath));
	FNKMLocalizationDocument Published;
	FNKMLocalizationResult Missing;
	TestFalse(TEXT("Required text missing blocks publish"), FNKMTextAuthoring::MakePublishedDocument(Session, Published, Missing));
	TestTrue(TEXT("Incomplete draft allowed"), FNKMTextAuthoring::SaveDraft(Session, Result));
	FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString = TEXT("Item name");
	TestTrue(TEXT("Restore draft succeeds"), FNKMTextAuthoring::RestoreDraft(Session, Result));
	TestTrue(TEXT("Incomplete draft restored"), FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString.IsEmpty());
	FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString = TEXT("Item name");
	TestTrue(TEXT("Optional absent text allowed"), FNKMTextAuthoring::MakePublishedDocument(Session, Published, Result));
	TestEqual(TEXT("Optional empty field omitted"), Published.Tables[0].Entries.Num(), 1);
	FString Backup;
	const FString TablePackage = Settings->MakeConventionalTablePackagePath(Profile.TableId);
	const FString TableObjectPath = TablePackage + TEXT(".") + FPackageName::GetLongPackageAssetName(TablePackage);
	const FString TableFilename = FPackageName::LongPackageNameToFilename(TablePackage, FPackageName::GetAssetPackageExtension());
	auto FailAfterSync = [](const FNKMLocalizationDocument& Document, TArray<FNKMStringTableDiff>& Diffs, FNKMLocalizationResult& SyncResult)
	{
		if (!FNKMStringTableSynchronizer::Sync(Document, Diffs, SyncResult)) { return false; }
		return false; // Inject failure after the real disk and memory changes, not just at preflight.
	};
	FNKMLocalizationResult FirstRollback;
	TestFalse(TEXT("Failed first publication reports failure"), FNKMTextAuthoring::PublishWithSyncForTesting(Session, Backup, FirstRollback, FailAfterSync));
	TestFalse(TEXT("Failed first publication removes only its new JSON"), FPaths::FileExists(Session.SourcePath));
	TestFalse(TEXT("Failed first publication removes its new table file"), FPaths::FileExists(TableFilename));
	TestNull(TEXT("Failed first table is detached from original object path"), FindObject<UStringTable>(nullptr, *TableObjectPath));
	TestFalse(TEXT("Successful rollback permits retry"), Session.bRecoveryRequired);
	TestFalse(TEXT("Failed first publication retains unpublished session baseline"), Session.bSourceExisted);
	TestEqual(TEXT("Failed first publication retains edited text"), FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString, FString(TEXT("Item name")));
	const bool bPublished = FNKMTextAuthoring::Publish(Session, Backup, Result);
	TestTrue(TEXT("Source saved and table synchronized"), bPublished);
	if (!bPublished) { for (const auto& D : Result.Diagnostics) { AddError(D.ToString()); } return false; }
	UStringTable* Generated = LoadObject<UStringTable>(nullptr, *(TablePackage + TEXT(".") + FPackageName::GetLongPackageAssetName(TablePackage)));
	if (!TestNotNull(TEXT("Generated String Table loads"), Generated)) { return false; }
	Fixtures.Assets.Add(Generated);
	FText Text;
	TestTrue(TEXT("Runtime uses the same safe key rule"), UNKMLocalizationTextLibrary::TryResolveBoundText(Profile.ProfileName, TEXT("1001"), TEXT("DisplayName"), Text));
	TestEqual(TEXT("Runtime text matches authoring"), Text.ToString(), FString(TEXT("Item name")));
	TestFalse(TEXT("Optional field can hide popup"), UNKMLocalizationTextLibrary::TryResolveBoundText(Profile.ProfileName, TEXT("1001"), TEXT("HelpText"), Text));
	FNKMLocalizationResult Repeat;
	TestTrue(TEXT("Repeated publish is safe"), FNKMTextAuthoring::Publish(Session, Backup, Repeat));
	TestTrue(TEXT("Previous asset backup has an inventory"), FPaths::FileExists(Backup / TEXT("Assets.txt")));
	TArray<uint8> SourceBytes, AssetBytes;
	FFileHelper::LoadFileToArray(SourceBytes, *Session.SourcePath);
	SourceBytes.Insert({0xEF, 0xBB, 0xBF}, 0); // Encoding/BOM must be restored exactly, not reserialized.
	FFileHelper::SaveArrayToFile(SourceBytes, *Session.SourcePath);
	FFileHelper::LoadFileToArray(AssetBytes, *TableFilename);
	const FString OriginalBaseline = Session.OriginalJson;
	FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString = TEXT("Edited pending text");
	FNKMLocalizationResult ExistingRollback;
	TestFalse(TEXT("Existing publication rolls back after disk save"), FNKMTextAuthoring::PublishWithSyncForTesting(Session, Backup, ExistingRollback,
		[&](const auto& Document, auto& Diffs, auto& SyncResult)
		{
			if (!FNKMStringTableSynchronizer::Sync(Document, Diffs, SyncResult)) { return false; }
			Generated->GetPackage()->GetMetaData().SetValue(Generated, TEXT("FailedPublishOnly"), TEXT("temporary"));
			return false;
		}));
	TArray<uint8> RestoredSourceBytes, RestoredAssetBytes;
	FFileHelper::LoadFileToArray(RestoredSourceBytes, *Session.SourcePath);
	FFileHelper::LoadFileToArray(RestoredAssetBytes, *TableFilename);
	TestTrue(TEXT("JSON rollback preserves original bytes including BOM"), RestoredSourceBytes == SourceBytes);
	TestTrue(TEXT("Table rollback preserves original package bytes"), RestoredAssetBytes == AssetBytes);
	TestFalse(TEXT("Package metadata restored including removed failure-only values"), Generated->GetPackage()->GetMetaData().HasValue(Generated, TEXT("FailedPublishOnly")));
	TestFalse(TEXT("Existing restored package is clean"), Generated->GetPackage()->IsDirty());
	TestEqual(TEXT("Failed existing publication retains original baseline"), Session.OriginalJson, OriginalBaseline);
	TestEqual(TEXT("Unpublished edits remain available"), FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString, FString(TEXT("Edited pending text")));
	FText RestoredText;
	TestTrue(TEXT("Runtime table still resolves after rollback"), UNKMLocalizationTextLibrary::TryResolveBoundText(Profile.ProfileName, TEXT("1001"), TEXT("DisplayName"), RestoredText));
	TestEqual(TEXT("Runtime sees original text without editor restart"), RestoredText.ToString(), FString(TEXT("Item name")));
	FNKMLocalizationResult Retry;
	TestTrue(TEXT("Retry succeeds without reopening"), FNKMTextAuthoring::Publish(Session, Backup, Retry));
	FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString = TEXT("Item name");
	TestTrue(TEXT("Fixture text restored for mixed native gather"), FNKMTextAuthoring::Publish(Session, Backup, Retry));
	const FString AssetFilename = FPackageName::LongPackageNameToFilename(TablePackage, FPackageName::GetAssetPackageExtension());
	const FString SourceBeforeRefusal = Session.OriginalJson;
	Generated->MarkPackageDirty();
	FNKMLocalizationResult Unsaved;
	TestFalse(TEXT("Unsaved table rejects publication before JSON changes"), FNKMTextAuthoring::Publish(Session, Backup, Unsaved));
	Generated->GetPackage()->SetDirtyFlag(false);
	FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*AssetFilename, true);
	FNKMLocalizationResult ReadOnly;
	TestFalse(TEXT("Read-only table rejects publication before JSON changes"), FNKMTextAuthoring::Publish(Session, Backup, ReadOnly));
	FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*AssetFilename, false);
	FString CurrentJson;
	FFileHelper::LoadFileToString(CurrentJson, *Session.SourcePath);
	TestEqual(TEXT("Refused publishes preserve source"), CurrentJson, SourceBeforeRefusal);
	FNKMTextBindingCoverageReport Coverage;
	auto Provider = FNKMLocalizationRecordProviderFactory::Create(Profile, {}, Repeat);
	TestTrue(TEXT("Coverage accepts missing optional key"), FNKMTextBindingCoverageValidator::Validate(Profile, *Provider, Published, Coverage, Repeat));
	Records->AddRow(TEXT("1002"), FTableRowBase());
	TestTrue(TEXT("New record snapshot saved"), SaveFixture(Records));
	FNKMLocalizationResult ChangedIds;
	TestFalse(TEXT("Unrefreshed IDs reject publish"), FNKMTextAuthoring::Publish(Session, Backup, ChangedIds));
	TestTrue(TEXT("New IDs reconcile"), FNKMTextAuthoring::Reconcile(Session, Repeat));
	TestTrue(TEXT("Existing text retained after ID addition"), FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString == TEXT("Item name"));
	Records->RemoveRow(TEXT("1001"));
	Records->RemoveRow(TEXT("1002"));
	TestTrue(TEXT("Removed record snapshot saved"), SaveFixture(Records));
	TestTrue(TEXT("Removed IDs reconcile"), FNKMTextAuthoring::Reconcile(Session, Repeat));
	TestTrue(TEXT("Unfilled removed drafts do not block publication"), FNKMTextAuthoring::MakePublishedDocument(Session, Published, Repeat));
	TestEqual(TEXT("Previously published orphan text retained"), Published.Tables[0].Entries.Num(), 1);
	Records->AddRow(TEXT("1001"), FTableRowBase());
	TestTrue(TEXT("Original record snapshot restored"), SaveFixture(Records));
	TestTrue(TEXT("Returning record reconnects to old text"), FNKMTextAuthoring::Reconcile(Session, Repeat));
	const FString ManualAlias = Settings->TableIdPrefix.IsEmpty() ? TEXT("ManualTest") : Settings->TableIdPrefix + TEXT(".ManualTest");
	const FString ManualPackage = Settings->MakeConventionalTablePackagePath(FName(*ManualAlias));
	UStringTable* Manual = NewObject<UStringTable>(CreatePackage(*ManualPackage), *FPackageName::GetLongPackageAssetName(ManualPackage), RF_Public | RF_Standalone);
	Manual->GetMutableStringTable()->SetNamespace(TEXT("UI.Standalone"));
	Manual->GetMutableStringTable()->SetSourceString(TEXT("Button label"), TEXT("Play game"), {});
	Fixtures.Assets.Add(Manual);
	TestTrue(TEXT("Standalone UI table saved"), SaveFixture(Manual));
	FNKMTextBindingProfile Claim = Profile;
	Claim.ProfileName = TEXT("ManualClaim");
	Claim.TableId = *ManualAlias;
	Claim.AuthoringSourceFile = TEXT("ManualClaim.json");
	Settings->TextBindingProfiles.Add(Claim);
	FNKMTextAuthoringSession ClaimSession;
	FNKMLocalizationResult ClaimResult;
	if (TestTrue(TEXT("Manual claim preview opens without writing"), FNKMTextAuthoring::Open(Claim.ProfileName, ClaimSession, ClaimResult)))
	{
		FindEntry(ClaimSession, TEXT("1001"), TEXT("DisplayName"))->SourceString = TEXT("Do not overwrite UI");
		TestFalse(TEXT("Authoring refuses to take ownership of manual table"), FNKMTextAuthoring::Publish(ClaimSession, Backup, ClaimResult));
		TestFalse(TEXT("Rejected ownership creates no JSON"), FPaths::FileExists(ClaimSession.SourcePath));
		FString Unchanged;
		TestTrue(TEXT("Standalone UI entry retained"), Manual->GetStringTable()->GetSourceString(TEXT("Button label"), Unchanged));
		TestEqual(TEXT("Manual source unchanged"), Unchanged, FString(TEXT("Play game")));
	}
	Settings->TextBindingProfiles.Pop();
	FNKMLocalizationDocument Dialogue;
	Dialogue.Target = Settings->LocalizationTargetName; Dialogue.NativeCulture = Settings->NativeCulture;
	const FString DialogueAlias = Settings->TableIdPrefix.IsEmpty() ? TEXT("DialogueTest") : Settings->TableIdPrefix + TEXT(".DialogueTest");
	const FString DialoguePackage = Settings->MakeConventionalTablePackagePath(FName(*DialogueAlias));
	Dialogue.Tables.Add({DialogueAlias, DialoguePackage, {{TEXT("Text.G1234"), TEXT("Dialogue line"), {}}}});
	TestTrue(TEXT("Dialogue source written"), FNKMLocalizationSourceWriter::SaveStructuredJson(Session.SourcePath.Replace(TEXT("Items.json"), TEXT("Dialogue.json")), Dialogue, Result));
	TArray<FNKMStringTableDiff> Diffs;
	TestTrue(TEXT("Dialogue table generated"), FNKMStringTableSynchronizer::Sync(Dialogue, Diffs, Result));
	UStringTable* DialogueAsset = LoadObject<UStringTable>(nullptr, *(DialoguePackage + TEXT(".") + FPackageName::GetLongPackageAssetName(DialoguePackage)));
	if (DialogueAsset) { Fixtures.Assets.Add(DialogueAsset); }
	FNKMLocalizationTextIndex Index;
	TestTrue(TEXT("Mixed current sources index without PO"), FNKMLocalizationTextIndexBuilder::Build(Index, Result));
	TestEqual(TEXT("All three channels indexed"), Index.Entries.Num(), 3);
	TestEqual(TEXT("Only generated channels enter sync"), FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(Index).Tables.Num(), 2);
	const FString Owners = Generated->GetPackage()->GetMetaData().GetValue(Generated, TEXT("NKM.Localization.SourceFiles"));
	Generated->GetPackage()->GetMetaData().SetValue(Generated, TEXT("NKM.Localization.SourceFiles"), *(Owners + TEXT("\n") + (SavedRoot / TEXT("Source/MissingSibling.json"))));
	FNKMLocalizationResult MissingSibling;
	FNKMLocalizationTextIndex PartialIndex;
	TestFalse(TEXT("One surviving source does not hide a missing shared-table owner"), FNKMLocalizationTextIndexBuilder::Build(PartialIndex, MissingSibling));
	Generated->GetPackage()->GetMetaData().SetValue(Generated, TEXT("NKM.Localization.SourceFiles"), *Owners);
	const FString MovedSource = Session.SourcePath + TEXT(".test-hidden");
	IFileManager::Get().Move(*MovedSource, *Session.SourcePath, false, false);
	FNKMLocalizationResult MissingOwner;
	FNKMLocalizationTextIndex MissingIndex;
	TestFalse(TEXT("Published JSON loss is not reclassified as manual UI"), FNKMLocalizationTextIndexBuilder::Build(MissingIndex, MissingOwner));
	FNKMLocalizationResult MissingCoverage;
	TestFalse(TEXT("Draft exemption never hides a published missing source"), FNKMTextBindingCoverageValidator::ValidateConfiguredProfiles(MissingCoverage));
	IFileManager::Get().Move(*Session.SourcePath, *MovedSource, false, false);
	// Native Gather/Export proves the three channels reach one PO without touching project targets/config.
	const FString Output = SavedRoot / TEXT("Target");
	const FString Config = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), SavedRoot / TEXT("Gather.ini"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Config), true);
	const FString Common = FString::Printf(TEXT("[CommonSettings]\nSourcePath=%s\nDestinationPath=%s\nNativeCulture=ko\nCulturesToGenerate=ko\nCulturesToGenerate=en\nManifestName=Fixture.manifest\nArchiveName=Fixture.archive\nPortableObjectName=Fixture.po\nResourceName=Fixture.locres\n\n"), *Output, *Output);
	const FString Gather = Common + TEXT("[GatherTextStep0]\nCommandletClass=GatherTextFromAssets\nIncludePathFilters=")
		+ PackageRoot.Replace(TEXT("/Game/"), TEXT("Content/")) + TEXT("/*\nPackageFileNameFilters=*.uasset\nSkipGatherCache=false\n\n[GatherTextStep1]\nCommandletClass=GenerateGatherManifest\n\n[GatherTextStep2]\nCommandletClass=GenerateGatherArchive\n\n[GatherTextStep3]\nCommandletClass=InternationalizationExport\nbExportLoc=true\nLocalizedTextCollapseMode=ELocalizedTextCollapseMode::IdenticalTextIdAndSource\nPOFormat=EPortableObjectFormat::Unreal\n");
	FFileHelper::SaveStringToFile(Gather, *Config);
	const FString Executable = FPaths::ConvertRelativePathToFull(FPaths::EngineDir() / TEXT("Binaries/Win64/UnrealEditor-Cmd.exe"));
	int32 ExitCode = -1;
	const FString Args = FString::Printf(TEXT("\"%s\" -run=GatherText -Config=\"%s\" -unattended -nop4 -NullRHI -nosound -abslog=\"%s\""),
		*FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath()), *Config, *(FPaths::GetPath(Config) / TEXT("Gather.log")));
	FPlatformProcess::ExecProcess(*Executable, *Args, &ExitCode, nullptr, nullptr);
	TestEqual(TEXT("Native mixed Gather/Export succeeds"), ExitCode, 0);
	const FString POPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Output / TEXT("en/Fixture.po"));
	FString PO;
	TestTrue(TEXT("One English PO created"), FFileHelper::LoadFileToString(PO, *POPath));
	TestTrue(TEXT("PO contains standalone UI"), PO.Contains(TEXT("Play game")));
	TestTrue(TEXT("PO contains data JSON"), PO.Contains(TEXT("Item name")));
	TestTrue(TEXT("PO contains Dialogue JSON"), PO.Contains(TEXT("Dialogue line")));
	FPortableObjectFormatDOM DOM; FText ParseError;
	if (DOM.FromString(PO, &ParseError))
	{
		for (auto It = DOM.GetEntriesIterator(); It; ++It) { if (!It.Value()->MsgId.IsEmpty()) { It.Value()->MsgStr = {TEXT("Translated ") + It.Value()->MsgId}; } }
		FFileHelper::SaveStringToFile(DOM.ToString(), *POPath);
		const FString CompileConfig = FPaths::GetPath(Config) / TEXT("ImportCompile.ini");
		FFileHelper::SaveStringToFile(Common + TEXT("[GatherTextStep0]\nCommandletClass=InternationalizationExport\nbImportLoc=true\nLocalizedTextCollapseMode=ELocalizedTextCollapseMode::IdenticalTextIdAndSource\nPOFormat=EPortableObjectFormat::Unreal\n\n[GatherTextStep1]\nCommandletClass=GenerateTextLocalizationResource\n"), *CompileConfig);
		const FString CompileArgs = Args.Replace(*Config, *CompileConfig).Replace(TEXT("Gather.log"), TEXT("ImportCompile.log"));
		FPlatformProcess::ExecProcess(*Executable, *CompileArgs, &ExitCode, nullptr, nullptr);
		TestEqual(TEXT("Native Import/Compile succeeds"), ExitCode, 0);
		TestTrue(TEXT("English LocRes generated"), FPaths::FileExists(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Output / TEXT("en/Fixture.locres"))));
	}
	else { AddError(ParseError.ToString()); }
	TArray<uint8> BeforeRecoverySource, BeforeRecoveryAsset;
	FFileHelper::LoadFileToArray(BeforeRecoverySource, *Session.SourcePath);
	FFileHelper::LoadFileToArray(BeforeRecoveryAsset, *TableFilename);
	FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString = TEXT("Failed IO edit");
	FNKMLocalizationResult FailedRecovery;
	AddExpectedError(TEXT("Error deleting file .*ST_Ter_AuthoringTest\\.uasset"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Asset rollback IO failure is reported"), FNKMTextAuthoring::PublishWithSyncForTesting(Session, Backup, FailedRecovery,
		[&](const auto& Document, auto& Diffs, auto& SyncResult)
		{
			if (!FNKMStringTableSynchronizer::Sync(Document, Diffs, SyncResult)) { return false; }
			FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*TableFilename, true);
			return false;
		}));
	TestTrue(TEXT("Incomplete recovery blocks automatic republish"), Session.bRecoveryRequired);
	FNKMLocalizationResult Blocked;
	TestFalse(TEXT("Incomplete recovery cannot overwrite more files"), FNKMTextAuthoring::Publish(Session, Backup, Blocked));
	FNKMLocalizationResult RecoveryDraft;
	TestTrue(TEXT("Draft can still preserve edits during incomplete recovery"), FNKMTextAuthoring::SaveDraft(Session, RecoveryDraft));
	FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*TableFilename, false);
	FFileHelper::SaveArrayToFile(BeforeRecoveryAsset, *TableFilename);
	Generated->GetPackage()->SetDirtyFlag(false);
	FNKMLocalizationResult Reopen;
	TestTrue(TEXT("Reopen after explicit fixture recovery succeeds"), FNKMTextAuthoring::Open(Profile.ProfileName, Session, Reopen));
	FindEntry(Session, TEXT("1001"), TEXT("DisplayName"))->SourceString = TEXT("Concurrent publish edit");
	const FString ExternalJson = Session.OriginalJson + TEXT("\n\n");
	FNKMLocalizationResult Concurrent;
	TestFalse(TEXT("Concurrent source change during sync triggers recovery guard"), FNKMTextAuthoring::PublishWithSyncForTesting(Session, Backup, Concurrent,
		[&](const auto& Document, auto& Diffs, auto& SyncResult)
		{
			if (!FNKMStringTableSynchronizer::Sync(Document, Diffs, SyncResult)) { return false; }
			FFileHelper::SaveStringToFile(ExternalJson, *Session.SourcePath);
			return false;
		}));
	FString PreservedExternal;
	FFileHelper::LoadFileToString(PreservedExternal, *Session.SourcePath);
	TestEqual(TEXT("Rollback never overwrites concurrent external source edits"), PreservedExternal, ExternalJson);
	TestTrue(TEXT("Concurrent conflict requires explicit recovery"), Session.bRecoveryRequired);
	// Restore only this test's unique source file before checking the preflight conflict path.
	FFileHelper::SaveArrayToFile(BeforeRecoverySource, *Session.SourcePath);
	TestTrue(TEXT("Fixture can reopen after resolving concurrent edit"), FNKMTextAuthoring::Open(Profile.ProfileName, Session, Reopen));
	FFileHelper::SaveStringToFile(Session.OriginalJson + TEXT("\n"), *Session.SourcePath);
	FNKMLocalizationResult Conflict;
	TestFalse(TEXT("External source change refuses overwrite"), FNKMTextAuthoring::Publish(Session, Backup, Conflict));
	return true;
}

#endif
