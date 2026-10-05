#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/StringTableRegistry.h"
#include "LocalizationConfigurationScript.h"
#include "LocalizationSettings.h"
#include "LocalizationTargetTypes.h"
#include "Dom/JsonObject.h"
#include "Engine/DataTable.h"
#include "NKMLocalizationSourceReader.h"
#include "NKMLocalizationSourceWriter.h"
#include "NKMLocalizationOneClickPipeline.h"
#include "NKMLocalizationPathConfigurator.h"
#include "NKMLocalizationPipelineRunner.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationTargetManager.h"
#include "NKMLocalizationTextIndex.h"
#include "NKMLocalizationValidator.h"
#include "NKMGameplayTextCsvAuditor.h"
#include "NKMStringTableSynchronizer.h"
#include "NKMTextRef.h"
#include "NKMTextBindingCoverageValidator.h"
#include "NKMTextBindingReconciler.h"
#include "NKMTranslationStatusAnalyzer.h"
#include "Tests/NKMTextRefDataTableTestTypes.h"

namespace
{
	FString MakeNKMLocalizationTestFile(const TCHAR* Prefix, const TCHAR* Extension)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("Automation/NKMLocalization");
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::CreateTempFilename(*Directory, Prefix, Extension);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMLocalizationUnrealTargetTest,
	"NKM.Localization.Target.UnrealIntegration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMLocalizationUnrealTargetTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationResult FirstSyncResult;
	FNKMLocalizationTargetSyncReport FirstSyncReport;
	TestTrue(
		TEXT("Existing Unreal target synchronizes"),
		FNKMLocalizationTargetManager::EnsureTarget(FirstSyncResult, &FirstSyncReport));
	TestFalse(TEXT("Existing Unreal target is not recreated"), FirstSyncReport.bCreated);
	TestFalse(TEXT("Synchronized Unreal target needs no update"), FirstSyncReport.bUpdated);

	FNKMLocalizationResult SecondSyncResult;
	FNKMLocalizationTargetSyncReport SecondSyncReport;
	TestTrue(
		TEXT("Repeated synchronization succeeds"),
		FNKMLocalizationTargetManager::EnsureTarget(SecondSyncResult, &SecondSyncReport));
	TestFalse(TEXT("Repeated synchronization is idempotent"), SecondSyncReport.bCreated || SecondSyncReport.bUpdated);

	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	TestEqual(
		TEXT("Authoring sources use the configured localization root"),
		Settings->GetNormalizedAuthoringSourceRoot(),
		FString(TEXT("Content/Ter/Localization/Source")));
	TestEqual(
		TEXT("Target artifacts use the Ter localization root"),
		Settings->GetNormalizedLocalizationTargetRoot(),
		FString(TEXT("Content/Ter/Localization/Targets")) / Settings->LocalizationTargetName);
	const ULocalizationTargetSet* TargetSet = ULocalizationSettings::GetGameTargetSet();
	if (!TestNotNull(TEXT("Unreal game localization target set exists"), TargetSet))
	{
		return false;
	}

	TArray<const ULocalizationTarget*> MatchingTargets;
	for (const ULocalizationTarget* Target : TargetSet->TargetObjects)
	{
		if (Target && Target->Settings.Name == Settings->LocalizationTargetName)
		{
			MatchingTargets.Add(Target);
		}
	}
	if (!TestEqual(TEXT("Exactly one NKM target exists"), MatchingTargets.Num(), 1))
	{
		return false;
	}

	const ULocalizationTarget* Target = MatchingTargets[0];
	TestTrue(TEXT("Target has a stable GUID"), Target->Settings.Guid.IsValid());
	TestEqual(TEXT("Native culture index is first"), Target->Settings.NativeCultureIndex, 0);
	TestEqual(
		TEXT("Target culture count matches NKM settings"),
		Target->Settings.SupportedCulturesStatistics.Num(),
		Settings->SupportedCultures.Num());
	for (int32 Index = 0; Index < Settings->SupportedCultures.Num(); ++Index)
	{
		TestEqual(
			FString::Printf(TEXT("Culture %d matches"), Index),
			Target->Settings.SupportedCulturesStatistics[Index].CultureName,
			Settings->SupportedCultures[Index]);
	}

	TestTrue(TEXT("Package gather is enabled"), Target->Settings.GatherFromPackages.IsEnabled);
	TestFalse(TEXT("Source gather is disabled"), Target->Settings.GatherFromTextFiles.IsEnabled);
	const TArray<FString> GatherRoots = Settings->GetGatherAssetRoots();
	TestEqual(TEXT("Managed package includes match settings"), Target->Settings.GatherFromPackages.IncludePathWildcards.Num(), GatherRoots.Num());
	for (int32 Index = 0; Index < GatherRoots.Num() && Index < Target->Settings.GatherFromPackages.IncludePathWildcards.Num(); ++Index)
	{
		FString ExpectedPath = GatherRoots[Index];
		ExpectedPath.RemoveFromStart(TEXT("/Game/"));
		ExpectedPath = TEXT("Content/") + ExpectedPath + TEXT("/*");
		TestEqual(
			TEXT("Package gather points at generated String Tables"),
			Target->Settings.GatherFromPackages.IncludePathWildcards[Index].Pattern,
			ExpectedPath);
	}

	for (const FString& ConfigPath : LocalizationConfigurationScript::GetConfigPaths(Target))
	{
		TestTrue(
			FString::Printf(TEXT("Generated target config exists: %s"), *FPaths::GetCleanFilename(ConfigPath)),
			FPaths::FileExists(ConfigPath));
	}
	FNKMLocalizationResult PathResult;
	TestTrue(TEXT("NKM paths are restored after Unreal config generation"), FNKMLocalizationPathConfigurator::Apply(PathResult));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMTextBindingSettingsTest,
	"NKM.Localization.Binding.ProjectSettings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMTextBindingSettingsTest::RunTest(const FString& Parameters)
{
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	if (!TestFalse(TEXT("Supported cultures are configured"), Settings->SupportedCultures.IsEmpty()))
	{
		return false;
	}
	TestEqual(TEXT("Native culture is first"), Settings->SupportedCultures[0], Settings->NativeCulture);

	FNKMTextRef ItemDisplayName;
	TestTrue(TEXT("Item binding resolves"), Settings->TryMakeTextReference(
		TEXT("Items"), TEXT("Item_1"), TEXT("DisplayName"), ItemDisplayName));
	TestEqual(TEXT("Item binding table"), ItemDisplayName.TableId, FName(TEXT("Ter.Items")));
	TestEqual(TEXT("Item binding key"), ItemDisplayName.Key, FString(TEXT("Item.Item_1.DisplayName")));

	FNKMTextRef UnknownField;
	TestFalse(TEXT("Unknown binding field is rejected"), Settings->TryMakeTextReference(
		TEXT("Items"), TEXT("Item_1"), TEXT("Unknown"), UnknownField));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMLocalizationStructuredJsonTest,
	"NKM.Localization.Source.StructuredJson",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMLocalizationStructuredJsonTest::RunTest(const FString& Parameters)
{
	const auto* Settings = GetDefault<UNKMLocalizationSettings>();
	const FString TableId = Settings->TableIdPrefix.IsEmpty() ? TEXT("UI") : Settings->TableIdPrefix + TEXT(".UI");
	const FString Source = FString::Printf(TEXT(R"JSON(
{
  "schemaVersion": 1,
  "target": "%s",
  "nativeCulture": "%s",
  "tables": [{
    "id": "%s",
    "assetPath": "%s",
    "entries": [{
      "key": "Shop.BuyAction",
      "source": "구매",
      "comment": "상점 구매 버튼",
      "tags": ["UI", "Button"]
    }]
  }]
}
)JSON"), *Settings->LocalizationTargetName, *Settings->NativeCulture, *TableId, *Settings->MakeConventionalTablePackagePath(FName(*TableId)));

	FNKMLocalizationDocument Document;
	FNKMLocalizationResult Result;
	TestTrue(TEXT("Structured JSON parses"), FNKMLocalizationSourceReader::ParseJson(Source, {}, Document, Result));
	TestTrue(TEXT("Structured JSON validates"), FNKMLocalizationValidator::Validate(Document, Result));
	TestFalse(TEXT("Structured JSON has no errors"), Result.HasErrors());
	TestEqual(TEXT("One table parsed"), Document.Tables.Num(), 1);
	TestEqual(TEXT("One entry parsed"), Document.Tables[0].Entries.Num(), 1);
	TestEqual(TEXT("Comment metadata retained"), Document.Tables[0].Entries[0].MetaData.FindRef(TEXT("Comment")), FString(TEXT("상점 구매 버튼")));
	return !Result.HasErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMLocalizationSimpleJsonTest,
	"NKM.Localization.Source.SimpleKeyValueJson",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMLocalizationSimpleJsonTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationSourceContext Context;
	Context.TableId = TEXT("Ter.Items");
	Context.AssetPath = TEXT("/Game/Ter/Localization/StringTables/ST_Ter_Items");

	FNKMLocalizationDocument Document;
	FNKMLocalizationResult Result;
	TestTrue(
		TEXT("Simple key-value JSON parses"),
		FNKMLocalizationSourceReader::ParseJson(TEXT(R"JSON({"Weapon.Hose.DisplayName":"호스"})JSON"), Context, Document, Result));
	TestTrue(TEXT("Simple key-value JSON validates"), FNKMLocalizationValidator::Validate(Document, Result));
	TestEqual(TEXT("Native culture defaults to ko"), Document.NativeCulture, FString(TEXT("ko")));

	Document.NativeCulture = TEXT("en");
	FNKMLocalizationResult InvalidCultureResult;
	TestFalse(
		TEXT("Non-ko native culture is rejected"),
		FNKMLocalizationValidator::Validate(Document, InvalidCultureResult));

	Document.NativeCulture = TEXT("ko");
	Document.Tables[0].AssetPath = TEXT("/Game/Ter/Localization/StringTables/ST_NKM_ItemText");
	FNKMLocalizationResult AliasMismatchResult;
	TestFalse(
		TEXT("Source asset must match runtime alias mapping"),
		FNKMLocalizationValidator::Validate(Document, AliasMismatchResult));

	TArray<FNKMStringTableDiff> InvalidDiffs;
	FNKMLocalizationResult InvalidSyncResult;
	TestFalse(
		TEXT("Synchronizer refuses invalid document before asset access"),
		FNKMStringTableSynchronizer::Sync(Document, InvalidDiffs, InvalidSyncResult));
	TestTrue(TEXT("Rejected sync produces no asset diffs"), InvalidDiffs.IsEmpty());
	return !Result.HasErrors() && InvalidCultureResult.HasErrors() && InvalidSyncResult.HasErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMLocalizationCsvAndDuplicateTest,
	"NKM.Localization.Source.CsvAndDuplicateValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMLocalizationCsvAndDuplicateTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationSourceContext Context;
	Context.TableId = TEXT("Ter.UI");
	Context.AssetPath = TEXT("/Game/Ter/Localization/StringTables/ST_Ter_UI");

	FNKMLocalizationDocument Document;
	FNKMLocalizationResult Result;
	const FString Source = TEXT("Key,SourceString,Comment\nShop.BuyAction,구매,버튼\nshop.buyaction,Buy,Duplicate");
	TestTrue(TEXT("CSV parses before semantic validation"), FNKMLocalizationSourceReader::ParseCsv(Source, Context, Document, Result));
	TestFalse(TEXT("Case-only duplicate is rejected"), FNKMLocalizationValidator::Validate(Document, Result));
	TestTrue(TEXT("Duplicate produces an error"), Result.HasErrors());
	return Result.HasErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMStringTableDiffTest,
	"NKM.Localization.StringTable.SemanticDiff",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMStringTableDiffTest::RunTest(const FString& Parameters)
{
	UStringTable* Existing = NewObject<UStringTable>();
	Existing->GetMutableStringTable()->SetNamespace(TEXT("Ter.UI"));
	Existing->GetMutableStringTable()->SetSourceString(TEXT("Shop.BuyAction"), TEXT("구매"), FString());

	FNKMLocalizationTable Desired;
	Desired.Id = TEXT("Ter.UI");
	Desired.AssetPath = TEXT("/Game/Ter/Localization/StringTables/ST_Ter_UI");
	Desired.Entries.Add({TEXT("Shop.BuyAction"), TEXT("구매"), {}});

	const FNKMStringTableDiff NoChange = FNKMStringTableSynchronizer::BuildDiff(Existing, Desired);
	TestFalse(TEXT("Identical table has no semantic changes"), NoChange.HasChanges());

	Desired.Entries[0].SourceString = TEXT("구매하기");
	const FNKMStringTableDiff Changed = FNKMStringTableSynchronizer::BuildDiff(Existing, Desired);
	TestEqual(TEXT("Source edit is one update"), Changed.Updated, 1);

	Desired.Entries[0].MetaData.Add(TEXT("Comment"), TEXT("상점 구매 버튼"));
	FNKMStringTableSynchronizer::ApplyToAsset(*Existing, Desired);
	const FNKMStringTableDiff AfterApply = FNKMStringTableSynchronizer::BuildDiff(Existing, Desired);
	TestFalse(TEXT("Applied table is idempotent"), AfterApply.HasChanges());

	FString AppliedSource;
	TestTrue(
		TEXT("Applied source exists"),
		Existing->GetStringTable()->GetSourceString(TEXT("Shop.BuyAction"), AppliedSource));
	TestEqual(TEXT("Applied source matches"), AppliedSource, FString(TEXT("구매하기")));
	return !NoChange.HasChanges() && Changed.Updated == 1 && !AfterApply.HasChanges();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMLocalizationOneClickProgressTest,
	"NKM.Localization.Pipeline.OneClickProgress",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMLocalizationOneClickProgressTest::RunTest(const FString& Parameters)
{
	const int32 TotalSteps = FNKMLocalizationOneClickPipelineTask::GetTotalStepCount();
	TestEqual(TEXT("Build All exposes granular user-facing stages"), TotalSteps, 13);
	TestEqual(
		TEXT("Progress starts at zero"),
		FNKMLocalizationOneClickPipelineTask::CalculateProgressFraction(0),
		0.0f);
	TestEqual(
		TEXT("Progress finishes at one"),
		FNKMLocalizationOneClickPipelineTask::CalculateProgressFraction(TotalSteps),
		1.0f);
	TestEqual(
		TEXT("Progress clamps completed steps"),
		FNKMLocalizationOneClickPipelineTask::CalculateProgressFraction(TotalSteps + 1),
		1.0f);

	float PreviousProgress = -1.0f;
	for (int32 StepIndex = 0; StepIndex < TotalSteps; ++StepIndex)
	{
		TestFalse(
			*FString::Printf(TEXT("Stage %d has a display name"), StepIndex + 1),
			FNKMLocalizationOneClickPipelineTask::GetStageName(StepIndex).IsEmpty());
		const float Progress = FNKMLocalizationOneClickPipelineTask::CalculateProgressFraction(StepIndex);
		TestTrue(
			*FString::Printf(TEXT("Stage %d progress is monotonic"), StepIndex + 1),
			Progress > PreviousProgress);
		PreviousProgress = Progress;
	}
	FNKMLocalizationOneClickPipelineTask CancelledTask(false);
	CancelledTask.RequestCancel();
	CancelledTask.Advance();
	TestTrue(TEXT("Cancellation finishes the pipeline between stages"), CancelledTask.IsFinished());
	TestFalse(TEXT("Cancelled pipeline is not reported as successful"), CancelledTask.WasSuccessful());
	TestTrue(TEXT("Cancellation emits a diagnostic"), CancelledTask.GetResult().Diagnostics.ContainsByPredicate(
		[](const FNKMLocalizationDiagnostic& Diagnostic)
		{
			return Diagnostic.Code == TEXT("NKMLOC-ONECLICK-CANCELLED");
		}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMLocalizationPOLedgerDiffTest,
	"NKM.Localization.Pipeline.POLedgerDiff",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMLocalizationPOLedgerDiffTest::RunTest(const FString& Parameters)
{
	const TMap<FString, FString> Expected = {
		{TEXT("ko/NKMText.po"), TEXT("aaa")},
		{TEXT("en/NKMText.po"), TEXT("bbb")}};

	TMap<FString, FString> Current = Expected;
	TArray<FString> Changed;
	FNKMLocalizationPOLedger::FindChangedFiles(Expected, Current, Changed);
	TestTrue(TEXT("Identical PO snapshot is clean"), Changed.IsEmpty());

	Current[TEXT("en/NKMText.po")] = TEXT("changed");
	Current.Add(TEXT("ja/NKMText.po"), TEXT("new"));
	Changed.Reset();
	FNKMLocalizationPOLedger::FindChangedFiles(Expected, Current, Changed);
	TestEqual(TEXT("Changed and added PO files are detected"), Changed.Num(), 2);
	TestEqual(TEXT("Changed paths are deterministic"), Changed[0], FString(TEXT("en/NKMText.po")));
	TestEqual(TEXT("Added path is detected"), Changed[1], FString(TEXT("ja/NKMText.po")));

	return Changed.Num() == 2;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMTextRefParseTest,
	"NKM.Localization.Gameplay.TextReference",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMTextRefParseTest::RunTest(const FString& Parameters)
{
	FNKMTextRef FullReference;
	TestTrue(TEXT("Full reference parses"), FNKMTextRef::Parse(TEXT("Ter.Items::Weapon.Hose.DisplayName"), NAME_None, FullReference));
	TestEqual(TEXT("Alias retained"), FullReference.TableId, FName(TEXT("Ter.Items")));
	TestEqual(TEXT("Key retained"), FullReference.Key, FString(TEXT("Weapon.Hose.DisplayName")));

	FNKMTextRef KeyOnlyReference;
	TestTrue(TEXT("Key-only reference parses with profile table"), FNKMTextRef::Parse(TEXT("Weapon.Hose.Description"), TEXT("Ter.Items"), KeyOnlyReference));
	TestFalse(TEXT("Key-only reference without table is rejected"), FNKMTextRef::Parse(TEXT("Weapon.Hose.Description"), NAME_None, KeyOnlyReference));

	FName RuntimeTableId;
	TestTrue(TEXT("Conventional alias resolves"), FNKMTextRef::ResolveTableId(TEXT("Ter.Items"), RuntimeTableId));
	TestEqual(
		TEXT("Conventional object path generated"),
		RuntimeTableId,
		FName(TEXT("/Game/Ter/Localization/StringTables/ST_Ter_Items.ST_Ter_Items")));

	const TCHAR* ImportedBuffer = TEXT("\"Ter.UI::Shop.BuyAction\"");
	FNKMTextRef Imported;
	TestTrue(TEXT("CSV property token imports"), Imported.ImportTextItem(ImportedBuffer, PPF_Delimited, nullptr, GWarn));
	TestEqual(TEXT("Imported token round-trips"), Imported.ToString(), FString(TEXT("Ter.UI::Shop.BuyAction")));

	UPackage* ResolvePackage = CreatePackage(TEXT("/Game/Ter/Localization/StringTables/ST_NKM_TestResolve"));
	UStringTable* ResolveTable = NewObject<UStringTable>(ResolvePackage, TEXT("ST_NKM_TestResolve"), RF_Public | RF_Standalone | RF_Transient);
	ResolveTable->GetMutableStringTable()->SetNamespace(TEXT("Ter.TestResolve"));
	ResolveTable->GetMutableStringTable()->SetSourceString(TEXT("Sample.Key"), TEXT("실제 해석"), FString());
	ResolveTable->GetMutableStringTable()->SetSourceString(
		TEXT("Formatted.Key"),
		TEXT("{PlayerName}: {Input} / {Count} {Count}|plural(one=item,other=items) / {Gender}|gender(he,she,they)"),
		FString());
	FName TestRuntimeTableId;
	TestTrue(TEXT("Test alias resolves"), FNKMTextRef::ResolveTableId(TEXT("Ter.TestResolve"), TestRuntimeTableId));
	FStringTableRegistry::Get().RegisterStringTable(TestRuntimeTableId, ResolveTable->GetMutableStringTable());
	const FNKMTextRef RuntimeReference(TEXT("Ter.TestResolve"), TEXT("Sample.Key"));
	TestEqual(TEXT("Preloaded table resolves without loading"), RuntimeReference.Resolve().ToString(), FString(TEXT("실제 해석")));

	const FNKMTextRef FormattedReference(TEXT("Ter.TestResolve"), TEXT("Formatted.Key"));
	const TArray<FNKMTextFormatArgument> FormatArguments = {
		UNKMLocalizationTextLibrary::MakeTextArgument(TEXT("PlayerName"), FText::FromString(TEXT("Ari"))),
		UNKMLocalizationTextLibrary::MakeTextArgument(TEXT("Input"), FText::FromString(TEXT("Jump"))),
		UNKMLocalizationTextLibrary::MakeIntegerArgument(TEXT("Count"), 2),
		UNKMLocalizationTextLibrary::MakeGenderArgument(TEXT("Gender"), ENKMTextGender::Feminine)};
	TestEqual(
		TEXT("Text, input, plural, and gender arguments format a String Table reference"),
		UNKMLocalizationTextLibrary::FormatTextReference(FormattedReference, FormatArguments).ToString(),
		FString(TEXT("Ari: Jump / 2 items / she")));

	UDataTable* DataTable = NewObject<UDataTable>();
	DataTable->RowStruct = FNKMTextRefDataTableTestRow::StaticStruct();
	const TArray<FString> ImportProblems = DataTable->CreateTableFromCSVString(
		TEXT("Name,DisplayName\nHose,Ter.Items::Weapon.Hose.DisplayName"));
	TestTrue(TEXT("Actual DataTable CSV import has no problem"), ImportProblems.IsEmpty());
	const FNKMTextRefDataTableTestRow* ImportedRow = DataTable->FindRow<FNKMTextRefDataTableTestRow>(TEXT("Hose"), TEXT("NKM localization test"));
	TestNotNull(TEXT("Imported DataTable row exists"), ImportedRow);
	if (ImportedRow)
	{
		TestEqual(TEXT("DataTable imports FNKMTextRef"), ImportedRow->DisplayName.ToString(), FString(TEXT("Ter.Items::Weapon.Hose.DisplayName")));
	}
	FStringTableRegistry::Get().UnregisterStringTable(TestRuntimeTableId);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMGameplayTextCsvAuditTest,
	"NKM.Localization.Gameplay.CsvMissingKeyAudit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMGameplayTextCsvAuditTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationDocument Document;
	Document.Tables.Add({
		TEXT("Ter.Items"),
		TEXT("/Game/Ter/Localization/StringTables/ST_Ter_Items"),
		{{TEXT("Weapon.Hose.DisplayName"), TEXT("호스"), {}}}});

	const FString CsvPath = MakeNKMLocalizationTestFile(TEXT("NKMTextAudit"), TEXT(".csv"));
	const FString Csv = TEXT("ItemId,DisplayName,Description\nHose,Weapon.Hose.DisplayName,Ter.Items::Weapon.Hose.Missing");
	TestTrue(TEXT("Fixture CSV saved"), FFileHelper::SaveStringToFile(Csv, *CsvPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));

	FNKMGameplayTextCsvAuditReport Audit;
	FNKMLocalizationResult Result;
	TestFalse(
		TEXT("Missing reference fails audit"),
		FNKMGameplayTextCsvAuditor::AuditFile(CsvPath, Document, TEXT("Ter.Items"), {}, Audit, Result));
	TestEqual(TEXT("Two references checked"), Audit.CheckedReferenceCount, 2);
	TestEqual(TEXT("One missing key reported"), Audit.Issues.Num(), 1);
	if (!Audit.Issues.IsEmpty())
	{
		TestEqual(TEXT("Missing key code"), Audit.Issues[0].Code, FString(TEXT("NKMLOC_AUDIT_KEY")));
	}

	IFileManager::Get().Delete(*CsvPath, false, true);
	return Audit.Issues.Num() == 1;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMGameplayTextCsvStrictAuditTest,
	"NKM.Localization.Gameplay.CsvStrictAudit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMGameplayTextCsvStrictAuditTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationDocument Document;
	Document.Tables.Add({
		TEXT("Ter.Items"),
		TEXT("/Game/Ter/Localization/StringTables/ST_Ter_Items"),
		{{TEXT("Weapon.Hose.DisplayName"), TEXT("호스"), {}}}});

	const FString CsvPath = MakeNKMLocalizationTestFile(TEXT("NKMTextStrictAudit"), TEXT(".csv"));
	TestTrue(TEXT("Empty-ref CSV saved"), FFileHelper::SaveStringToFile(
		TEXT("ItemId,DisplayName\nHose,"), *CsvPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	FNKMGameplayTextCsvAuditReport EmptyAudit;
	FNKMLocalizationResult EmptyResult;
	TestFalse(TEXT("Empty required reference fails"), FNKMGameplayTextCsvAuditor::AuditFile(
		CsvPath, Document, TEXT("Ter.Items"), {}, EmptyAudit, EmptyResult));
	TestTrue(TEXT("Empty reference is reported"), EmptyAudit.Issues.ContainsByPredicate(
		[](const FNKMGameplayTextCsvIssue& Issue) { return Issue.Code == TEXT("NKMLOC_AUDIT_EMPTY_REF"); }));

	TestTrue(TEXT("Duplicate-header CSV saved"), FFileHelper::SaveStringToFile(
		TEXT("ItemId,DisplayName,displayname\nHose,Ter.Items::Weapon.Hose.DisplayName,Ter.Items::Weapon.Hose.DisplayName"),
		*CsvPath,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	FNKMGameplayTextCsvAuditReport DuplicateAudit;
	FNKMLocalizationResult DuplicateResult;
	TestFalse(TEXT("Case-only duplicate header fails"), FNKMGameplayTextCsvAuditor::AuditFile(
		CsvPath, Document, TEXT("Ter.Items"), {}, DuplicateAudit, DuplicateResult));
	TestTrue(TEXT("Duplicate header creates diagnostic"), DuplicateResult.HasErrors());

	IFileManager::Get().Delete(*CsvPath, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMLocalizationSourceWriterRoundTripTest,
	"NKM.Localization.Source.WriterRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMLocalizationSourceWriterRoundTripTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationDocument Original;
	Original.Target = GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName;
	Original.NativeCulture = GetDefault<UNKMLocalizationSettings>()->NativeCulture;
	Original.Tables.Add({
		TEXT("Ter.UI"),
		TEXT("/Game/Ter/Localization/StringTables/ST_Ter_UI"),
		{{TEXT("Shop.BuyAction"), TEXT("구매"), {{TEXT("Comment"), TEXT("구매 버튼")}}}}});
	TSharedRef<FJsonObject> Redirect = MakeShared<FJsonObject>();
	Redirect->SetStringField(TEXT("tableId"), TEXT("Ter.UI"));
	Redirect->SetStringField(TEXT("from"), TEXT("Shop.Buy"));
	Redirect->SetStringField(TEXT("to"), TEXT("Shop.BuyAction"));
	Original.Redirects.Add(MakeShared<FJsonValueObject>(Redirect));

	const FString JsonPath = MakeNKMLocalizationTestFile(TEXT("NKMTextWriter"), TEXT(".json"));
	FNKMLocalizationResult SaveResult;
	TestTrue(TEXT("Canonical JSON saves"), FNKMLocalizationSourceWriter::SaveStructuredJson(JsonPath, Original, SaveResult));

	FNKMLocalizationDocument Loaded;
	FNKMLocalizationResult LoadResult;
	FNKMLocalizationSourceContext Context;
	TestTrue(TEXT("Saved JSON loads"), FNKMLocalizationSourceReader::LoadFile(JsonPath, Context, Loaded, LoadResult));
	TestTrue(TEXT("Saved JSON validates"), FNKMLocalizationValidator::Validate(Loaded, LoadResult));
	TestEqual(TEXT("Round-trip table count"), Loaded.Tables.Num(), 1);
	TestEqual(TEXT("Round-trip source"), Loaded.Tables[0].Entries[0].SourceString, FString(TEXT("구매")));
	TestEqual(TEXT("Redirect records survive round-trip"), Loaded.Redirects.Num(), 1);

	IFileManager::Get().Delete(*JsonPath, false, true);
	return !SaveResult.HasErrors() && !LoadResult.HasErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMTextBindingReconcileCoverageTest,
	"NKM.Localization.Binding.ReconcileAndCoverage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMTextBindingReconcileCoverageTest::RunTest(const FString& Parameters)
{
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	const FNKMTextBindingProfile* Profile = Settings->FindTextBindingProfile(TEXT("Items"));
	if (!TestNotNull(TEXT("Items profile exists"), Profile))
	{
		return false;
	}

	const FString CsvPath = MakeNKMLocalizationTestFile(TEXT("NKMBindingRecords"), TEXT(".csv"));
	TestTrue(TEXT("Record CSV saved"), FFileHelper::SaveStringToFile(
		TEXT("ItemID,NumericValue\nItem_1,10\nItem_2,20"),
		*CsvPath,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));

	FNKMLocalizationResult ProviderResult;
	TUniquePtr<INKMLocalizationRecordProvider> Provider = FNKMLocalizationRecordProviderFactory::Create(*Profile, CsvPath, ProviderResult);
	if (!TestTrue(TEXT("CSV record provider created"), Provider.IsValid()))
	{
		IFileManager::Get().Delete(*CsvPath, false, true);
		return false;
	}

	FNKMLocalizationDocument Document;
	Document.Target = Settings->LocalizationTargetName;
	Document.NativeCulture = Settings->NativeCulture;
	FNKMLocalizationTable& Table = Document.Tables.AddDefaulted_GetRef();
	Table.Id = Profile->TableId.ToString();
	Table.AssetPath = Settings->MakeConventionalTablePackagePath(Profile->TableId);
	Table.Entries.Add({TEXT("Item.Item_1.DisplayName"), TEXT("One"), {}});
	Table.Entries.Add({TEXT("Item.Item_1.Description"), TEXT("First"), {}});

	FNKMTextBindingReconcileReport ReconcileReport;
	FNKMLocalizationResult ReconcileResult;
	TestTrue(TEXT("Binding reconcile succeeds"), FNKMTextBindingReconciler::Reconcile(*Profile, *Provider, Document, ReconcileReport, ReconcileResult));
	TestEqual(TEXT("Two missing fields generated"), ReconcileReport.AddedKeys.Num(), 2);
	TestEqual(TEXT("Existing entry metadata repaired"), ReconcileReport.UpdatedMetadataKeys.Num(), 2);

	for (FNKMLocalizationEntry& Entry : Table.Entries)
	{
		if (Entry.SourceString.IsEmpty()) Entry.SourceString = TEXT("Pending native text filled");
	}
	FNKMTextBindingCoverageReport CoverageReport;
	FNKMLocalizationResult CoverageResult;
	TestTrue(TEXT("Complete generated bindings pass coverage"), FNKMTextBindingCoverageValidator::Validate(*Profile, *Provider, Document, CoverageReport, CoverageResult));
	TestEqual(TEXT("Four keys expected"), CoverageReport.ExpectedKeyCount, 4);
	TestTrue(TEXT("No keys missing"), CoverageReport.MissingKeys.IsEmpty());

	IFileManager::Get().Delete(*CsvPath, false, true);
	return !ProviderResult.HasErrors() && !ReconcileResult.HasErrors() && !CoverageResult.HasErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMTranslationStatusAnalyzerTest,
	"NKM.Localization.Translation.StatusAnalyzer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMTranslationStatusAnalyzerTest::RunTest(const FString& Parameters)
{
	const FString PO = TEXT(R"PO(msgid ""
msgstr "Project-Id-Version: NKMText\n"

msgctxt "A"
msgid "Hello {Name}"
msgstr "안녕 {Name}"

#, fuzzy
msgctxt "B"
msgid "Old"
msgstr "이전"

msgctxt "C"
msgid "Missing"
msgstr ""

msgctxt "D"
msgid "Count {Count}"
msgstr "개수 {Other}"

msgctxt "E"
msgid "{Count} {Count}|plural(one=item,other=items) for {Gender}|gender(him,her,them)"
msgstr "{Count} {Count}|plural(one=항목,other=항목) / {Gender}|gender(그,그녀,그들)"
)PO");
	FNKMTranslationStatus Status;
	FString Error;
	TestTrue(TEXT("PO status parses"), FNKMTranslationStatusAnalyzer::AnalyzeString(PO, Status, Error));
	TestEqual(TEXT("Two translated, including plural/gender format"), Status.Translated, 2);
	TestEqual(TEXT("One stale"), Status.Stale, 1);
	TestEqual(TEXT("One missing"), Status.Missing, 1);
	TestEqual(TEXT("One invalid"), Status.Invalid, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMLocalizationUnifiedTextIndexTest,
	"NKM.Localization.Index.UnifiedSources",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMLocalizationUnifiedTextIndexTest::RunTest(const FString& Parameters)
{
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	FNKMLocalizationIndexedDocument First;
	First.SourcePath = TEXT("First.json");
	First.Document.Target = Settings->LocalizationTargetName;
	First.Document.NativeCulture = Settings->NativeCulture;
	First.Document.Tables.Add({
		TEXT("Ter.Dialogue"),
		Settings->MakeConventionalTablePackagePath(FName(TEXT("Ter.Dialogue"))),
		{{TEXT("Intro.First"), TEXT("첫 문장"), {}}}});

	FNKMLocalizationIndexedDocument Second = First;
	Second.SourcePath = TEXT("Second.json");
	Second.Document.Tables[0].Entries = {{TEXT("Intro.Second"), TEXT("둘째 문장"), {}}};

	FNKMLocalizationTextIndex Index;
	FNKMLocalizationResult Result;
	TestTrue(
		TEXT("Distinct source files merge into one index"),
		FNKMLocalizationTextIndexBuilder::BuildFromDocuments({First, Second}, Index, Result));
	TestEqual(TEXT("Two indexed texts"), Index.Entries.Num(), 2);
	const FNKMLocalizationDocument Merged = FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(Index);
	TestEqual(TEXT("One merged String Table"), Merged.Tables.Num(), 1);
	if (!Merged.Tables.IsEmpty())
	{
		TestEqual(TEXT("Both keys survive table merge"), Merged.Tables[0].Entries.Num(), 2);
	}

	Second.Document.Tables[0].Entries = {{TEXT("intro.first"), TEXT("충돌"), {}}};
	FNKMLocalizationTextIndex DuplicateIndex;
	FNKMLocalizationResult DuplicateResult;
	TestFalse(
		TEXT("Cross-file case-only duplicate identity is rejected"),
		FNKMLocalizationTextIndexBuilder::BuildFromDocuments({First, Second}, DuplicateIndex, DuplicateResult));
	TestTrue(TEXT("Duplicate diagnostic is emitted"), DuplicateResult.Diagnostics.ContainsByPredicate(
		[](const FNKMLocalizationDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("NKMLOC-INDEX-DUPLICATE"); }));

	const FString DiscoveryRoot = FPaths::ProjectSavedDir()
		/ TEXT("Automation/NKMLocalization")
		/ FString::Printf(TEXT("SourceDiscovery_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
	const FString NestedRoot = DiscoveryRoot / TEXT("Nested");
	IFileManager::Get().MakeDirectory(*NestedRoot, true);
	FFileHelper::SaveStringToFile(TEXT("{}"), *(DiscoveryRoot / TEXT("A.JSON")));
	FFileHelper::SaveStringToFile(TEXT("Key,Source\n"), *(DiscoveryRoot / TEXT("B.csv")));
	FFileHelper::SaveStringToFile(TEXT("{}"), *(NestedRoot / TEXT("C.json")));
	FFileHelper::SaveStringToFile(TEXT("ignored"), *(DiscoveryRoot / TEXT("Ignored.txt")));
	TArray<FString> DiscoveredSources;
	FNKMLocalizationTextIndexBuilder::DiscoverSourceFiles(DiscoveryRoot, DiscoveredSources);
	TestEqual(TEXT("Source discovery includes recursive JSON and CSV files only"), DiscoveredSources.Num(), 3);
	TestTrue(TEXT("Source discovery is deterministic"), DiscoveredSources.Num() < 2 || DiscoveredSources[0] < DiscoveredSources[1]);
	IFileManager::Get().DeleteDirectory(*DiscoveryRoot, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMLocalizationPortableObjectIndexTest,
	"NKM.Localization.Index.PortableObjectStatus",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMLocalizationPortableObjectIndexTest::RunTest(const FString& Parameters)
{
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	FNKMLocalizationIndexedDocument Source;
	Source.SourcePath = TEXT("Dialogue.json");
	Source.Document.Target = Settings->LocalizationTargetName;
	Source.Document.NativeCulture = Settings->NativeCulture;
	Source.Document.Tables.Add({
		TEXT("Ter.Dialogue"),
		Settings->MakeConventionalTablePackagePath(FName(TEXT("Ter.Dialogue"))),
		{{TEXT("Intro.Line"), TEXT("Hello {Name}"), {}}}});

	FNKMLocalizationTextIndex Index;
	FNKMLocalizationResult Result;
	TestTrue(TEXT("Source index builds"), FNKMLocalizationTextIndexBuilder::BuildFromDocuments({Source}, Index, Result));
	const FString PO = TEXT(R"PO(msgid ""
msgstr "Project-Id-Version: NKMText\n"

msgctxt "Ter.Dialogue,Intro.Line"
msgid "Hello {Name}"
msgstr "Hi {Name}"

msgctxt "Game.UI,Menu.Start"
msgid "Start"
msgstr "Start Game"
)PO");
	TestTrue(TEXT("PO applies to the unified index"), FNKMLocalizationTextIndexBuilder::ApplyPortableObjectString(TEXT("en"), PO, Index, Result));
	TestEqual(TEXT("Unreal-only identity is added"), Index.Entries.Num(), 2);

	const FNKMLocalizationIndexedText* SourceEntry = Index.Entries.FindByPredicate(
		[](const FNKMLocalizationIndexedText& Entry) { return Entry.Namespace == TEXT("Ter.Dialogue"); });
	if (TestNotNull(TEXT("NKM source entry remains indexed"), SourceEntry))
	{
		const FNKMLocalizationIndexedTranslation* Translation = SourceEntry->Translations.FindByPredicate(
			[](const FNKMLocalizationIndexedTranslation& Value) { return Value.Culture == TEXT("en"); });
		if (TestNotNull(TEXT("English status exists"), Translation))
		{
			TestEqual(TEXT("English translation is valid"), static_cast<uint8>(Translation->State), static_cast<uint8>(ENKMLocalizationTranslationState::Translated));
		}
	}
	const FNKMLocalizationIndexedText* UnrealEntry = Index.Entries.FindByPredicate(
		[](const FNKMLocalizationIndexedText& Entry) { return Entry.Namespace == TEXT("Game.UI"); });
	if (TestNotNull(TEXT("Unreal gathered entry exists"), UnrealEntry))
	{
		TestEqual(TEXT("Origin identifies Unreal gather"), static_cast<uint8>(UnrealEntry->Origin), static_cast<uint8>(ENKMLocalizationTextOrigin::UnrealGathered));
	}
	return !Result.HasErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMLocalizationProjectRegressionTest,
	"NKM.Localization.Regression.ProjectIndexIsDeterministicAndSynced",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMLocalizationProjectRegressionTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationTextIndex FirstIndex;
	FNKMLocalizationTextIndex SecondIndex;
	FNKMLocalizationResult FirstResult;
	FNKMLocalizationResult SecondResult;
	if (!TestTrue(TEXT("First project localization index build succeeds"),
		FNKMLocalizationTextIndexBuilder::Build(FirstIndex, FirstResult))
		|| !TestTrue(TEXT("Second project localization index build succeeds"),
			FNKMLocalizationTextIndexBuilder::Build(SecondIndex, SecondResult)))
	{
		return false;
	}

	TestEqual(TEXT("Repeated project index build has the same entry count"),
		SecondIndex.Entries.Num(), FirstIndex.Entries.Num());
	TMap<FString, FString> FirstSources;
	for (const FNKMLocalizationIndexedText& Entry : FirstIndex.Entries)
	{
		FirstSources.Add(Entry.Namespace + TEXT("::") + Entry.Key, Entry.SourceString);
		for (const FNKMLocalizationIndexedTranslation& Translation : Entry.Translations)
		{
			TestTrue(
				*FString::Printf(TEXT("Translation format is valid: %s::%s [%s]"),
					*Entry.Namespace, *Entry.Key, *Translation.Culture),
				Translation.State != ENKMLocalizationTranslationState::Invalid);
		}
	}
	for (const FNKMLocalizationIndexedText& Entry : SecondIndex.Entries)
	{
		const FString* FirstSource = FirstSources.Find(Entry.Namespace + TEXT("::") + Entry.Key);
		if (TestNotNull(TEXT("Repeated index retains every identity"), FirstSource))
		{
			TestEqual(TEXT("Repeated index retains every source string"), Entry.SourceString, *FirstSource);
		}
	}

	const FNKMLocalizationDocument MergedDocument =
		FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(FirstIndex);
	FNKMLocalizationResult ValidationResult;
	TestTrue(TEXT("Merged project source validates"),
		FNKMLocalizationValidator::Validate(MergedDocument, ValidationResult));
	TArray<FNKMStringTableDiff> Diffs;
	FNKMLocalizationResult PreviewResult;
	TestTrue(TEXT("Generated String Tables can be previewed"),
		FNKMStringTableSynchronizer::Preview(MergedDocument, Diffs, PreviewResult));
	TestFalse(TEXT("Generated String Tables are synchronized with project sources"),
		Diffs.ContainsByPredicate([](const FNKMStringTableDiff& Diff) { return Diff.HasChanges(); }));
	return true;
}

#endif
