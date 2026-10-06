#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Misc/ConfigCacheIni.h"
#include "PortableObjectFormatDOM.h"
#include "NKMLocalizationPublishTransaction.h"
#include "NKMLocalizationPipelineRunner.h"
#include "NKMLocalizationTargetManager.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationTextIndex.h"
#include "NKMLocalizationOneClickPipeline.h"
#include "NKMLocalizationSourceWriter.h"
#include "NKMLocalizationValidator.h"
#include "NKMStringTableSynchronizer.h"
#include "NKMTextRef.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMPublicationRollbackTest, "NKM.Localization.Hardening.PublicationRollback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMPublicationRollbackTest::RunTest(const FString& Parameters)
{
	const FString Root = TEXT("/Game/__NKMHardening/") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	UStringTable* Existing = NewObject<UStringTable>(CreatePackage(*(Root / TEXT("Existing"))), TEXT("Existing"), RF_Public | RF_Standalone);
	Existing->GetMutableStringTable()->SetNamespace(TEXT("Ter.Original"));
	Existing->GetMutableStringTable()->SetSourceString(TEXT("Key"), TEXT("Original"), FString());
	Existing->GetPackage()->GetMetaData().SetValue(Existing, TEXT("Owner"), TEXT("Original"));
	Existing->GetPackage()->SetDirtyFlag(false);
	const FString File = FPaths::ProjectSavedDir() / TEXT("Automation") / (FGuid::NewGuid().ToString() + TEXT(".txt"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	FFileHelper::SaveStringToFile(TEXT("original file"), *File);
	FString Error;
	FString NewPath;
	{
		FNKMLocalizationPublishTransaction Publication;
		TestTrue(TEXT("Captures existing object and file"), Publication.CaptureAsset(Existing, false, Error) && Publication.CaptureFile(File, Error));
		Existing->GetMutableStringTable()->ClearSourceStrings();
		Existing->GetMutableStringTable()->SetNamespace(TEXT("Ter.Changed"));
		Existing->GetMutableStringTable()->SetSourceString(TEXT("NewKey"), TEXT("Changed"), FString());
		Existing->GetPackage()->GetMetaData().SetValue(Existing, TEXT("Owner"), TEXT("Changed"));
		Existing->GetPackage()->MarkPackageDirty();
		FFileHelper::SaveStringToFile(TEXT("changed file"), *File);
		UStringTable* Created = NewObject<UStringTable>(CreatePackage(*(Root / TEXT("Created"))), TEXT("Created"), RF_Public | RF_Standalone);
		NewPath = Created->GetPathName();
		TestTrue(TEXT("Captures newly created object"), Publication.CaptureAsset(Created, true, Error));
		FAssetRegistryModule::AssetCreated(Created);
		// Deliberately leave the transaction uncommitted, as a downstream sync failure would.
	}
	FString Value;
	TestTrue(TEXT("Source strings restored, not only UPROPERTY fields"), Existing->GetStringTable()->GetSourceString(TEXT("Key"), Value));
	TestEqual(TEXT("Original value restored"), Value, FString(TEXT("Original")));
	TestEqual(TEXT("Original namespace restored"), Existing->GetStringTable()->GetNamespace(), FString(TEXT("Ter.Original")));
	TestFalse(TEXT("Original clean package flag restored"), Existing->GetPackage()->IsDirty());
	TestEqual(TEXT("Original ownership metadata restored"), Existing->GetPackage()->GetMetaData().GetValue(Existing, TEXT("Owner")), FString(TEXT("Original")));
	TestNull(TEXT("New object removed from its public path"), FindObject<UObject>(nullptr, *NewPath));
	FFileHelper::LoadFileToString(Value, *File);
	TestEqual(TEXT("Original disk bytes restored"), Value, FString(TEXT("original file")));
	IFileManager::Get().Delete(*File);
	Existing->ClearFlags(RF_Public | RF_Standalone);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMFormatPublishGateTest, "NKM.Localization.Hardening.FormatPublishGate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMFormatPublishGateTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationTextIndex Index;
	Index.NativeCulture = TEXT("ko");
	FNKMLocalizationIndexedText& Entry = Index.Entries.AddDefaulted_GetRef();
	Entry.Namespace = TEXT("Ter.Dialogue");
	Entry.Key = TEXT("Text.Format");
	Entry.SourceString = TEXT("Hello {Name}");
	const FString PO = TEXT("msgctxt \"Ter.Dialogue,Text.Format\"\nmsgid \"Hello {Name}\"\nmsgstr \"Hi {name}\"\n");
	FNKMLocalizationResult ParseResult;
	TestTrue(TEXT("PO can be inspected even when translation is invalid"), FNKMLocalizationTextIndexBuilder::ApplyPortableObjectString(TEXT("en"), PO, Index, ParseResult));
	FNKMLocalizationResult PublishResult;
	TestFalse(TEXT("Case-mismatched argument blocks publication"), FNKMLocalizationTextIndexBuilder::ValidateTranslations(Index, PublishResult));
	TestTrue(TEXT("Blocking issue contains identity"), PublishResult.Diagnostics.ContainsByPredicate([](const auto& D) { return D.Key == TEXT("Text.Format"); }));
	FNKMLocalizationResult MissingResult;
	Entry.Translations[0].State = ENKMLocalizationTranslationState::Missing;
	TestTrue(TEXT("Untranslated entries allow native fallback"), FNKMLocalizationTextIndexBuilder::ValidateTranslations(Index, MissingResult));
	FNKMLocalizationTable CaseTable;
	CaseTable.Id = TEXT("Ter.Manual");
	CaseTable.AssetPath = TEXT("/Game/__NKMHardening/ST_Case");
	CaseTable.Entries.Add({TEXT("Text"), TEXT("Upper"), {}});
	CaseTable.Entries.Add({TEXT("text"), TEXT("Lower"), {}});
	FNKMLocalizationTextIndex CaseIndex;
	CaseIndex.NativeCulture = TEXT("ko");
	FNKMLocalizationResult CaseResult;
	TestTrue(TEXT("Native case-distinct keys remain distinct"), FNKMLocalizationTextIndexBuilder::AddStringTable(CaseTable, CaseIndex, CaseResult));
	TestEqual(TEXT("Both manual entries indexed"), CaseIndex.Entries.Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMTargetRefreshPathsTest, "NKM.Localization.Hardening.TargetRefreshPreservesPaths",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMTargetRefreshPathsTest::RunTest(const FString& Parameters)
{
	const FString Path = FPaths::ProjectConfigDir() / TEXT("Localization") / (GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName + TEXT("_Gather.ini"));
	FString Before, After;
	TestTrue(TEXT("Managed gather config exists"), FFileHelper::LoadFileToString(Before, *Path));
	FNKMLocalizationResult Result;
	TestTrue(TEXT("Refresh synchronizes target object"), FNKMLocalizationTargetManager::EnsureTarget(Result));
	FFileHelper::LoadFileToString(After, *Path);
	TestTrue(TEXT("Refresh leaves managed paths byte-for-byte unchanged"), Before.Equals(After, ESearchCase::CaseSensitive));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMAsyncStageTest, "NKM.Localization.Hardening.AsyncStagePolling",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMAsyncStageTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationPublishTransaction RestoreArtifacts;
	FNKMLocalizationResult BackupResult;
	if (!FNKMLocalizationPipelineRunner::CaptureArtifacts(RestoreArtifacts, BackupResult)) { AddError(TEXT("Could not snapshot project localization artifacts.")); return false; }
	FNKMLocalizationPipelineTask Task(TEXT("Gather"), true);
	double MaxPoll = 0;
	const double Started = FPlatformTime::Seconds();
	int32 PendingPolls = 0;
	while (!Task.IsFinished() && FPlatformTime::Seconds() - Started < 300.0)
	{
		const double Before = FPlatformTime::Seconds();
		Task.Advance();
		MaxPoll = FMath::Max(MaxPoll, FPlatformTime::Seconds() - Before);
		if (!Task.IsFinished()) { ++PendingPolls; FPlatformProcess::Sleep(0.01f); }
	}
	TestTrue(TEXT("Actual Gather commandlet finishes successfully"), Task.IsFinished() && Task.GetReport().bSucceeded);
	TestTrue(TEXT("Pending child is observed over multiple non-blocking polls"), PendingPolls > 1);
	TestTrue(TEXT("No poll blocks for the full commandlet duration"), MaxPoll < 2.0);
	if (!Task.GetReport().bSucceeded)
	{
		if (!Task.IsFinished()) { AddError(TEXT("Gather test timed out: ") + Task.GetLiveStatus()); }
		for (const auto& Diagnostic : Task.GetResult().Diagnostics)
		{
			if (Diagnostic.Severity == ENKMLocalizationDiagnosticSeverity::Error) { AddError(Diagnostic.Message); }
		}
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMSharedSourceMergeTest, "NKM.Localization.Hardening.SharedSourceContext",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMSharedSourceMergeTest::RunTest(const FString& Parameters)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("Automation/SharedSource") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	IFileManager::Get().MakeDirectory(*Root, true);
	auto* Settings = GetMutableDefault<UNKMLocalizationSettings>();
	TGuardValue<FString> SourceRoot(Settings->AuthoringSourceRoot.Path, Root);
	TGuardValue<FString> TableRoot(Settings->StringTableAssetRoot.Path, TEXT("/Game/__NKMSharedRegression/") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
	TGuardValue<TArray<FNKMTextBindingProfile>> Profiles(Settings->TextBindingProfiles, {});
	FNKMTextBindingProfile& Profile = Settings->TextBindingProfiles.AddDefaulted_GetRef();
	Profile.ProfileName = TEXT("SharedCSV");
	Profile.TableId = TEXT("Ter.SharedRegression");
	Profile.AuthoringSourceFile = TEXT("Other.csv");
	FFileHelper::SaveStringToFile(TEXT("Key,SourceString\nOther.Text,CSV source\n"), *(Root / TEXT("Other.csv")));
	FNKMLocalizationDocument Changed;
	Changed.Target = Settings->LocalizationTargetName;
	Changed.NativeCulture = Settings->NativeCulture;
	auto& Table = Changed.Tables.AddDefaulted_GetRef();
	Table.Id = Profile.TableId.ToString();
	Table.AssetPath = Settings->MakeConventionalTablePackagePath(Profile.TableId);
	Table.Entries.Add({TEXT("Own.Text"), TEXT("New source"), {}});
	FNKMLocalizationDocument Merged;
	FNKMLocalizationResult Result;
	TestTrue(TEXT("Single-source publication merges profile-context CSV"), FNKMLocalizationTextIndexBuilder::MergeRegisteredSource(Root / TEXT("Own.json"), Changed, Merged, Result));
	if (TestEqual(TEXT("Only affected shared table published"), Merged.Tables.Num(), 1))
	{
		TestEqual(TEXT("All owners' keys preserved"), Merged.Tables[0].Entries.Num(), 2);
		TestEqual(TEXT("All owners recorded"), Merged.Tables[0].OwnerSourceFiles.Num(), 2);
	}
	FNKMLocalizationIndexedDocument Upper, Lower;
	Upper.SourcePath = TEXT("Upper.json"); Upper.Document = Changed;
	Lower.SourcePath = TEXT("Lower.json"); Lower.Document = Changed;
	Lower.Document.Tables[0].Id = TEXT("Ter.sharedRegression");
	Lower.Document.Tables[0].Entries[0].Key = TEXT("Different.Text");
	FNKMLocalizationTextIndex Index;
	FNKMLocalizationResult CaseResult;
	TestFalse(TEXT("Case-only table alias across documents rejected"), FNKMLocalizationTextIndexBuilder::BuildFromDocuments({Upper, Lower}, Index, CaseResult));
	TestTrue(TEXT("Casing diagnostic returned"), CaseResult.Diagnostics.ContainsByPredicate([](const auto& D) { return D.Code == TEXT("NKMLOC-INDEX-TABLE-CASE"); }));
	UStringTable* Unsaved = NewObject<UStringTable>(CreatePackage(*Table.AssetPath), *FPackageName::GetLongPackageAssetName(Table.AssetPath), RF_Public | RF_Standalone);
	Unsaved->GetMutableStringTable()->SetNamespace(Table.Id);
	Unsaved->GetMutableStringTable()->SetSourceString(TEXT("Unsaved.Text"), TEXT("Designer edit"), FString());
	Unsaved->GetPackage()->SetDirtyFlag(true);
	TArray<FNKMStringTableDiff> Diffs;
	FNKMLocalizationResult UnsavedResult;
	TestFalse(TEXT("Synchronization cannot overwrite an unsaved destination table"), FNKMStringTableSynchronizer::Sync(Merged, Diffs, UnsavedResult));
	FString DesignerText;
	TestTrue(TEXT("Unsaved designer value retained"), Unsaved->GetStringTable()->GetSourceString(TEXT("Unsaved.Text"), DesignerText));
	Unsaved->GetPackage()->SetDirtyFlag(false);
	Unsaved->ClearFlags(RF_Public | RF_Standalone);
	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMConcurrentPublicationTest, "NKM.Localization.Hardening.ConcurrentEdits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMConcurrentPublicationTest::RunTest(const FString& Parameters)
{
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("Automation") / (FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".po"));
	FFileHelper::SaveStringToFile(TEXT("Original"), *File);
	FString Error, Current;
	{
		FNKMLocalizationPublishTransaction Publication;
		TestTrue(TEXT("Captures protected PO"), Publication.CaptureFile(File, Error, true));
		FFileHelper::SaveStringToFile(TEXT("Published"), *File);
		TestTrue(TEXT("Marks only our output"), Publication.RecordFileWrites({TEXT(".po")}, Error));
		FFileHelper::SaveStringToFile(TEXT("Translator edit"), *File);
		TestFalse(TEXT("Rollback refuses to overwrite a concurrent edit"), Publication.Rollback(Error));
		FFileHelper::LoadFileToString(Current, *File);
		TestEqual(TEXT("Translator content retained"), Current, FString(TEXT("Translator edit")));
		TestTrue(TEXT("Recovery path reported"), Error.Contains(TEXT("Original backup:")));
	}
	IFileManager::Get().Delete(*File);
	{
		FNKMLocalizationOneClickPipelineTask Task(false);
		{
			FNKMLocalizationOneClickPipelineTask Duplicate(false);
			TestTrue(TEXT("Second Build All is rejected without releasing the first lock"), Duplicate.IsFinished() && !Duplicate.WasSuccessful() && FNKMLocalizationOneClickPipelineTask::IsRunning());
		}
		auto* Settings = GetMutableDefault<UNKMLocalizationSettings>();
		TGuardValue<FString> Changed(Settings->NativeCulture, TEXT("fr"));
		Task.Advance();
		TestTrue(TEXT("Build All detects settings change before any writes"), Task.IsFinished() && !Task.WasSuccessful());
		TestTrue(TEXT("Specific drift diagnostic"), Task.GetResult().Diagnostics.ContainsByPredicate([](const auto& D) { return D.Code == TEXT("NKMLOC-CONFIG-CHANGED"); }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMModifierTypeTest, "NKM.Localization.Hardening.ModifierTypesAndCultures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMModifierTypeTest::RunTest(const FString& Parameters)
{
	TArray<FString> Errors, Warnings;
	const FNKMTextArgumentTypes Types = {{TEXT("Count"), ENKMTextFormatArgumentType::Integer}};
	TestFalse(TEXT("int64 cannot feed gender"), FNKMTextFormatValidator::Validate(TEXT("{Count}|gender(he,she,they)"), TEXT("en"), Types, Errors, Warnings));
	Errors.Reset(); Warnings.Reset();
	TestTrue(TEXT("int64 can feed plural"), FNKMTextFormatValidator::Validate(TEXT("{Count}|plural(one=item,other=items)"), TEXT("en"), Types, Errors, Warnings));
	Errors.Reset(); Warnings.Reset();
	TestFalse(TEXT("Required culture plural forms cannot be missing"), FNKMTextFormatValidator::Validate(TEXT("{Count}|plural(one=item,other=items)"), TEXT("ru"), Types, Errors, Warnings));
	Errors.Reset(); Warnings.Reset();
	TestTrue(TEXT("Redundant Korean plural is a warning, not a publish blocker"), FNKMTextFormatValidator::Validate(TEXT("{Count}|plural(one=item,other=items)"), TEXT("ko"), Types, Errors, Warnings));
	TestTrue(TEXT("Redundancy remains visible"), !Warnings.IsEmpty());
	Errors.Reset(); Warnings.Reset();
	TestTrue(TEXT("Escaped braces and modifier pipe remain literal"), FNKMTextFormatValidator::Validate(TEXT("`{Count`}`|gender(he,she,they)"), TEXT("en"), Types, Errors, Warnings));
	const FNKMTextArgumentTypes CasedTypes = {{TEXT("Name"), ENKMTextFormatArgumentType::Text}, {TEXT("name"), ENKMTextFormatArgumentType::Integer}};
	TMap<FName, FString> Metadata = {{TEXT("FormatArgumentTypes"), FNKMTextFormatValidator::WriteArgumentTypes(CasedTypes)}};
	FNKMTextArgumentTypes RestoredTypes;
	Errors.Reset();
	TestTrue(TEXT("Case-distinct argument metadata reads"), FNKMTextFormatValidator::ReadArgumentTypes(Metadata, RestoredTypes, Errors));
	TestEqual(TEXT("Case-distinct names preserved in metadata"), RestoredTypes.Num(), 2);
	const auto* UpperType = RestoredTypes.Find(TEXT("Name"));
	const auto* LowerType = RestoredTypes.Find(TEXT("name"));
	TestTrue(TEXT("Argument types round trip"), UpperType && LowerType && *UpperType == ENKMTextFormatArgumentType::Text && *LowerType == ENKMTextFormatArgumentType::Integer);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMNewCultureTest, "NKM.Localization.Hardening.NewCultureArtifacts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMNewCultureTest::RunTest(const FString& Parameters)
{
	auto* Settings = GetMutableDefault<UNKMLocalizationSettings>();
	const FString Token = TEXT("CultureRegression_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TGuardValue<FString> Target(Settings->LocalizationTargetName, Token);
	TGuardValue<FString> Native(Settings->NativeCulture, TEXT("ko"));
	TGuardValue<TArray<FString>> Cultures(Settings->SupportedCultures, {TEXT("ko"), TEXT("en"), TEXT("fr")});
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Settings->GetNormalizedLocalizationTargetRoot());
	IFileManager::Get().MakeDirectory(*(Root / TEXT("ko")), true);
	IFileManager::Get().MakeDirectory(*(Root / TEXT("en")), true);
	FFileHelper::SaveStringToFile(TEXT("manifest"), *(Root / (Token + TEXT(".manifest"))));
	for (const TCHAR* Culture : {TEXT("ko"), TEXT("en")})
	{
		FFileHelper::SaveStringToFile(TEXT("archive"), *(Root / Culture / (Token + TEXT(".archive"))));
		FFileHelper::SaveStringToFile(TEXT("po"), *(Root / Culture / (Token + TEXT(".po"))));
	}
	TArray<FString> Existing;
	FNKMLocalizationResult Result;
	TestTrue(TEXT("New culture missing both files is a bootstrap, not corruption"), FNKMLocalizationPipelineRunner::GetExistingCultures(Existing, Result));
	TestEqual(TEXT("Pre-import only existing cultures"), Existing.Num(), 2);
	TestTrue(TEXT("Existing cultures ledger recorded"), FNKMLocalizationPOLedger::Update(Result));
	IFileManager::Get().Delete(*(Root / TEXT("en") / (Token + TEXT(".po"))));
	FNKMLocalizationResult Missing;
	TestFalse(TEXT("Missing old PO is never treated as new culture"), FNKMLocalizationPipelineRunner::GetExistingCultures(Existing, Missing));
	IFileManager::Get().DeleteDirectory(*Root, false, true);
	IFileManager::Get().Delete(*(FPaths::ProjectContentDir() / TEXT("Ter/Localization/State") / (Token + TEXT("PoLedger.json"))));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMNewCulturePipelineTest, "NKM.Localization.Hardening.NewCulturePipeline",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNKMNewCulturePipelineTest::RunTest(const FString& Parameters)
{
	auto* Settings = GetMutableDefault<UNKMLocalizationSettings>();
	const FString Token = TEXT("CulturePipeline_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString PackageRoot = TEXT("/Game/__") + Token;
	TGuardValue<FString> Target(Settings->LocalizationTargetName, Token);
	TGuardValue<FString> Native(Settings->NativeCulture, TEXT("ko"));
	TGuardValue<TArray<FString>> Cultures(Settings->SupportedCultures, {TEXT("ko"), TEXT("en")});
	TGuardValue<FString> TableRoot(Settings->StringTableAssetRoot.Path, PackageRoot);
	TGuardValue<FString> SourceRoot(Settings->AuthoringSourceRoot.Path, TEXT("Saved/Automation/") + Token + TEXT("/NoJSON"));
	TGuardValue<TArray<FNKMTextBindingProfile>> Profiles(Settings->TextBindingProfiles, {});
	TGuardValue<TArray<FNKMStringTableAliasOverride>> Aliases(Settings->TableAliasOverrides, {});
	TGuardValue<TArray<FDirectoryPath>> DataRoots(Settings->DataTableAssetRoots, {});
	const FString Output = Settings->GetNormalizedLocalizationTargetRoot();
	const FString AbsoluteOutput = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Output);
	const FString ConfigRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectConfigDir()) / TEXT("Localization");
	UStringTable* TableAsset = nullptr;
	TArray<FString> ConfigFiles;
	ON_SCOPE_EXIT
	{
		if (TableAsset) { FAssetRegistryModule::AssetDeleted(TableAsset); TableAsset->GetPackage()->SetDirtyFlag(false); TableAsset->ClearFlags(RF_Public | RF_Standalone); }
		for (const FString& File : ConfigFiles) { GConfig->UnloadFile(File); IFileManager::Get().Delete(*File); }
		IFileManager::Get().DeleteDirectory(*AbsoluteOutput, false, true);
		IFileManager::Get().DeleteDirectory(*FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / (TEXT("__") + Token)), false, true);
		IFileManager::Get().Delete(*(FPaths::ProjectContentDir() / TEXT("Ter/Localization/State") / (Token + TEXT("PoLedger.json"))));
	};
	FNKMLocalizationDocument Document;
	Document.Target = Token; Document.NativeCulture = TEXT("ko");
	auto& Table = Document.Tables.AddDefaulted_GetRef();
	Table.Id = TEXT("Ter.CultureFixture"); Table.AssetPath = Settings->MakeConventionalTablePackagePath(FName(*Table.Id)); Table.bStandalone = true;
	Table.Entries.Add({TEXT("Item.Name"), TEXT("Sword"), {}});
	FNKMLocalizationResult SyncResult;
	TArray<FNKMStringTableDiff> Diffs;
	if (!TestTrue(TEXT("Fixture manual table saved"), FNKMStringTableSynchronizer::Sync(Document, Diffs, SyncResult))) { return false; }
	TableAsset = LoadObject<UStringTable>(nullptr, *Settings->MakeConventionalTableObjectPath(FName(*Table.Id)));
	auto WriteConfigs = [&]()
	{
		FString Common = FString::Printf(TEXT("[CommonSettings]\nNativeCulture=ko\nSourcePath=%s\nDestinationPath=%s\nManifestName=%s.manifest\nArchiveName=%s.archive\nPortableObjectName=%s.po\nResourceName=%s.locres\n"), *Output, *Output, *Token, *Token, *Token, *Token);
		for (const FString& Culture : Settings->SupportedCultures) { Common += TEXT("CulturesToGenerate=") + Culture + TEXT("\n"); }
		const TMap<FString, FString> Steps = {
			{TEXT("Gather"), FString::Printf(TEXT("\n[GatherTextStep0]\nCommandletClass=GatherTextFromAssets\nIncludePathFilters=Content/__%s/*\nPackageFileNameFilters=*.uasset\nShouldGatherFromEditorOnlyData=false\nSkipGatherCache=true\n\n[GatherTextStep1]\nCommandletClass=GenerateGatherManifest\n\n[GatherTextStep2]\nCommandletClass=GenerateGatherArchive\n\n[GatherTextStep3]\nCommandletClass=GenerateTextLocalizationReport\nbConflictReport=true\nConflictReportName=%s_Conflicts.txt\n"), *Token, *Token)},
			{TEXT("Export"), TEXT("\n[GatherTextStep0]\nCommandletClass=InternationalizationExport\nbExportLoc=true\nPOFormat=EPortableObjectFormat::Unreal\nLocalizedTextCollapseMode=ELocalizedTextCollapseMode::IdenticalTextIdAndSource\n")},
			{TEXT("Import"), TEXT("\n[GatherTextStep0]\nCommandletClass=InternationalizationExport\nbImportLoc=true\nPOFormat=EPortableObjectFormat::Unreal\nLocalizedTextCollapseMode=ELocalizedTextCollapseMode::IdenticalTextIdAndSource\n")},
			{TEXT("Compile"), TEXT("\n[GatherTextStep0]\nCommandletClass=GenerateTextLocalizationResource\n")}};
		for (const auto& Step : Steps)
		{
			const FString File = FConfigCacheIni::NormalizeConfigIniPath(ConfigRoot / (Token + TEXT("_") + Step.Key + TEXT(".ini")));
			ConfigFiles.AddUnique(File);
			GConfig->UnloadFile(File);
			if (!FFileHelper::SaveStringToFile(Common + Step.Value, *File)) { return false; }
		}
		return true;
	};
	auto Run = [&](const FString& Mode, const TArray<FString>& Subset)
	{
		FNKMLocalizationPipelineTask Task(Mode, false, Subset);
		const double Started = FPlatformTime::Seconds();
		while (!Task.IsFinished() && FPlatformTime::Seconds() - Started < 300.0) { Task.Advance(); FPlatformProcess::Sleep(0.01f); }
		if (!Task.IsFinished() || !Task.GetReport().bSucceeded)
		{
			for (const auto& D : Task.GetResult().Diagnostics) { if (D.Severity == ENKMLocalizationDiagnosticSeverity::Error) { AddError(D.ToString()); } }
			return TestTrue(*Mode, false);
		}
		return true;
	};
	if (!WriteConfigs() || !Run(TEXT("GatherExport"), {})) { return false; }
	const FString EnglishPO = AbsoluteOutput / TEXT("en") / (Token + TEXT(".po"));
	FString PO;
	FFileHelper::LoadFileToString(PO, *EnglishPO);
	FPortableObjectFormatDOM DOM;
	FText ParseError;
	if (!TestTrue(TEXT("English PO parses"), DOM.FromString(PO, &ParseError))) { return false; }
	for (auto It = DOM.GetEntriesIterator(); It; ++It) { if (It.Value()->MsgId == TEXT("Sword")) { It.Value()->MsgStr = {TEXT("English Sword")}; } }
	FFileHelper::SaveStringToFile(DOM.ToString(), *EnglishPO);
	Settings->SupportedCultures.Add(TEXT("fr"));
	if (!WriteConfigs()) { return false; }
	TArray<FString> Existing;
	FNKMLocalizationResult ExistingResult;
	if (!TestTrue(TEXT("New culture bootstrap detected"), FNKMLocalizationPipelineRunner::GetExistingCultures(Existing, ExistingResult))) { return false; }
	if (!Run(TEXT("ImportCompile"), Existing) || !Run(TEXT("GatherExport"), {}) || !Run(TEXT("ImportCompile"), {})) { return false; }
	TestTrue(TEXT("New culture PO created"), FPaths::FileExists(AbsoluteOutput / TEXT("fr") / (Token + TEXT(".po"))));
	TestTrue(TEXT("New culture LocRes created"), FPaths::FileExists(AbsoluteOutput / TEXT("fr") / (Token + TEXT(".locres"))));
	FFileHelper::LoadFileToString(PO, *EnglishPO);
	DOM.FromString(PO, &ParseError);
	bool bPreserved = false;
	for (auto It = DOM.GetEntriesIterator(); It; ++It) { bPreserved |= It.Value()->MsgId == TEXT("Sword") && It.Value()->MsgStr.Contains(TEXT("English Sword")); }
	TestTrue(TEXT("Old translator edit survives new culture Gather/Export"), bPreserved);
	{
		FNKMLocalizationPipelineTask Export(TEXT("Export"), false);
		Export.Advance();
		TestFalse(TEXT("Export child is asynchronous"), Export.IsFinished());
		for (auto It = DOM.GetEntriesIterator(); It; ++It) { if (It.Value()->MsgId == TEXT("Sword")) { It.Value()->MsgStr = {TEXT("External during export")}; } }
		TestTrue(TEXT("Concurrent translator edit saved"), FFileHelper::SaveStringToFile(DOM.ToString(), *EnglishPO));
		const double Started = FPlatformTime::Seconds();
		while (!Export.IsFinished() && FPlatformTime::Seconds() - Started < 300.0) { Export.Advance(); FPlatformProcess::Sleep(0.01f); }
		TestTrue(TEXT("Export refuses to publish over concurrent translator input"), Export.IsFinished() && !Export.GetReport().bSucceeded);
		FFileHelper::LoadFileToString(PO, *EnglishPO);
		TestTrue(TEXT("Concurrent translator edit survives commandlet and rollback"), PO.Contains(TEXT("External during export")));
		TestTrue(TEXT("Concurrent edit diagnostic exposed"), Export.GetResult().Diagnostics.ContainsByPredicate([](const auto& D) { return D.Code == TEXT("NKMLOC-PO-CONCURRENT-EDIT"); }));
	}
	return true;
}
#endif
