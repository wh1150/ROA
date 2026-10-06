#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "../../Items/TerItemCommonSheetParser.h"
#include "Items/TerItemRowData.h"
#include "Engine/DataTable.h"
#include "Internationalization/Text.h"
#include "Parser/SheetDataTableUtils.h"
#include "TerSheetImportTestTypes.h"
#include "EditorReimportHandler.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerItemSheetLocalizationTest,
	"Ter.Localization.DataTable.SheetReimportPreservesIdentity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerItemSheetLocalizationTest::RunTest(const FString& Parameters)
{
	UDataTable* Table = NewObject<UDataTable>(CreatePackage(*(TEXT("/Game/__TerSheetTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits))), TEXT("DT_Items"));
	Table->RowStruct = FTerItemCommonRow::StaticStruct();
	UTerItemCommonSheetParser* Parser = NewObject<UTerItemCommonSheetParser>();
	Parser->TargetTable = Table;
	const FString First = TEXT("{\"headers\":[\"RowName\",\"MaxStackCount\",\"DisplayName\",\"Description\",\"HelpText\"],\"rows\":[[\"1001\",\"1\",\"Sword\",\"Sharp\",\"\"],[\"1002\",\"2\",\"Shield\",\"Heavy\",\"Block\"]]}");
	FString Error;
	if (!TestTrue(TEXT("Sheet text import succeeds"), Parser->Parse(First, Error))) { AddError(Error); return false; }
	const FTerItemCommonRow* Row = Table->FindRow<FTerItemCommonRow>(TEXT("1001"), TEXT("Test"));
	const FString Namespace = FTextInspector::GetNamespace(Row->DisplayName).Get(FString());
	const FString Key = FTextInspector::GetKey(Row->DisplayName).Get(FString());
	TestFalse(TEXT("Sheet import assigns namespace"), Namespace.IsEmpty());
	TestFalse(TEXT("Sheet import assigns deterministic key"), Key.IsEmpty());
	TestEqual(TEXT("Source cell imported as FText"), Row->DisplayName.BuildSourceString(), FString(TEXT("Sword")));
	// A pre-existing custom identity must survive our custom importer, not just default generated keys.
	Table->FindRow<FTerItemCommonRow>(TEXT("1001"), TEXT("Test"))->Description = FText::ChangeKey(TEXT("Existing.Items"), TEXT("Custom key 1001"), FText::FromString(TEXT("Sharp")));
	const FString Reordered = TEXT("{\"headers\":[\"Description\",\"RowName\",\"DisplayName\",\"MaxStackCount\",\"HelpText\"],\"rows\":[[\"Heavy\",\"1002\",\"Shield\",\"2\",\"Block\"],[\"Very sharp\",\"1001\",\"Long Sword\",\"1\",\"\"]]}");
	TestTrue(TEXT("Reordered sheet reimports"), Parser->Parse(Reordered, Error));
	Row = Table->FindRow<FTerItemCommonRow>(TEXT("1001"), TEXT("Test"));
	TestEqual(TEXT("Reimport keeps namespace"), FTextInspector::GetNamespace(Row->DisplayName).Get(FString()), Namespace);
	TestEqual(TEXT("Reimport keeps key"), FTextInspector::GetKey(Row->DisplayName).Get(FString()), Key);
	TestEqual(TEXT("Reimport updates native source"), Row->DisplayName.BuildSourceString(), FString(TEXT("Long Sword")));
	TestEqual(TEXT("Custom identity survives"), FTextInspector::GetKey(Row->Description).Get(FString()), FString(TEXT("Custom key 1001")));
	FReimportManager::Instance()->OnPreReimport().Broadcast(Table);
	TestTrue(TEXT("Native CSV reimports"), Table->CreateTableFromCSVString(TEXT("Name,MaxStackCount,DisplayName,Description,HelpText\n1001,1,Long Sword,Very sharp,\n1002,2,Shield,Heavy,Block\n")).IsEmpty());
	FReimportManager::Instance()->OnPostReimport().Broadcast(Table, true);
	Row = Table->FindRow<FTerItemCommonRow>(TEXT("1001"), TEXT("Test"));
	TestEqual(TEXT("Editor native reimport retains custom key"), FTextInspector::GetKey(Row->Description).Get(FString()), FString(TEXT("Custom key 1001")));
	const FString BeforeFailure = Table->GetTableAsJSON();
	Table->GetPackage()->SetDirtyFlag(false);
	TestFalse(TEXT("Duplicate ID fails before changing rows"), Parser->Parse(TEXT("{\"headers\":[\"RowName\",\"MaxStackCount\"],\"rows\":[[\"1001\",\"1\"],[\"1001\",\"2\"]}"), Error));
	TestFalse(TEXT("Failed import returns a diagnostic"), Error.IsEmpty());
	TestEqual(TEXT("Failed parse preserves table exactly"), Table->GetTableAsJSON(), BeforeFailure);
	TestFalse(TEXT("Failed parse preserves saved/dirty state"), Table->GetPackage()->IsDirty());
	TestTrue(TEXT("Old numeric-only sheet remains supported"), Parser->Parse(TEXT("{\"headers\":[\"RowName\",\"MaxStackCount\"],\"rows\":[[\"1001\",\"3\"]]}"), Error));
	Row = Table->FindRow<FTerItemCommonRow>(TEXT("1001"), TEXT("Test"));
	TestEqual(TEXT("Missing text columns preserve source"), Row->DisplayName.BuildSourceString(), FString(TEXT("Long Sword")));
	TestEqual(TEXT("Missing text columns preserve key"), FTextInspector::GetKey(Row->Description).Get(FString()), FString(TEXT("Custom key 1001")));
	TestEqual(TEXT("Deleted row removed only from current table"), Table->GetRowMap().Num(), 1);
	Table->GetPackage()->SetDirtyFlag(false);
	UDataTable* FailureTable = NewObject<UDataTable>();
	FailureTable->RowStruct = FTerSheetImportFailureTestRow::StaticStruct();
	FTerSheetImportFailureTestRow Original;
	Original.SourceText = FText::ChangeKey(TEXT("BeforeFailure"), TEXT("Preserved"), FText::FromString(TEXT("Original")));
	FailureTable->AddRow(TEXT("Row"), Original);
	UDataTable* InvalidCandidate = NewObject<UDataTable>();
	InvalidCandidate->RowStruct = FTerSheetImportFailureTestRow::StaticStruct();
	FTerSheetImportFailureTestRow Invalid;
	Invalid.SourceText = FText::FromString(TEXT("Do not commit"));
	Invalid.bRejectImport = true;
	InvalidCandidate->AddRow(TEXT("Row"), Invalid);
	const FString FailureSnapshot = FailureTable->GetTableAsJSON();
	TestFalse(TEXT("Import-hook failure rejects candidate"), SheetDataTableUtils::ApplyParsedTable(FailureTable, InvalidCandidate, Error));
	TestEqual(TEXT("Import-hook failure restores source and identity"), FailureTable->GetTableAsJSON(), FailureSnapshot);
	return true;
}

#endif
