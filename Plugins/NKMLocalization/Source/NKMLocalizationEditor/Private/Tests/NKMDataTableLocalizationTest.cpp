#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Engine/DataTable.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/SavePackage.h"
#include "Internationalization/TextLocalizationResource.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationTextIndex.h"
#include "NKMTextBindingCoverageValidator.h"
#include "PortableObjectFormatDOM.h"
#include "NKMTextRefDataTableTestTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMDataTableLocalizationTest,
	"NKM.Localization.DataTable.DirectCSVAndNativePipeline",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDataTableLocalizationTest::RunTest(const FString& Parameters)
{
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Root = TEXT("/Game/__NKMDirectDataTest_") + Token;
	UDataTable* Table = NewObject<UDataTable>(CreatePackage(*(Root / TEXT("DT_Direct"))), TEXT("DT_Direct"), RF_Public | RF_Standalone);
	Table->RowStruct = FNKMSourceColumnTestRow::StaticStruct();
	const FString CSV = TEXT("Name,SourceName,SourceDescription,RecordId\n1001,Code,Sword,1\n1002,Code2,Shield,2\n");
	TestTrue(TEXT("Plain CSV imports"), Table->CreateTableFromCSVString(CSV).IsEmpty());
	const auto* First = Table->FindRow<FNKMSourceColumnTestRow>(TEXT("1001"), TEXT("Test"));
	const FString OriginalNamespace = FTextInspector::GetNamespace(First->SourceDescription).Get(FString());
	const FString OriginalKey = FTextInspector::GetKey(First->SourceDescription).Get(FString());
	TestFalse(TEXT("CSV FText has stable namespace"), OriginalNamespace.IsEmpty());
	TestFalse(TEXT("CSV FText has stable key"), OriginalKey.IsEmpty());
	TestTrue(TEXT("Reordered CSV imports"), Table->CreateTableFromCSVString(TEXT("Name,RecordId,SourceDescription,SourceName\n1002,2,Shield,Code2\n1001,1,Sword,Code\n")).IsEmpty());
	First = Table->FindRow<FNKMSourceColumnTestRow>(TEXT("1001"), TEXT("Test"));
	TestEqual(TEXT("CSV reorder keeps namespace"), FTextInspector::GetNamespace(First->SourceDescription).Get(FString()), OriginalNamespace);
	TestEqual(TEXT("CSV reorder keeps key"), FTextInspector::GetKey(First->SourceDescription).Get(FString()), OriginalKey);
	const FString Filename = FPackageName::LongPackageNameToFilename(Table->GetPackage()->GetName(), FPackageName::GetAssetPackageExtension());
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.SaveFlags = SAVE_NoError;
	if (!TestTrue(TEXT("Imported DataTable saves"), UPackage::SavePackage(Table->GetPackage(), Table, *Filename, SaveArgs))) { return false; }
	FAssetRegistryModule::AssetCreated(Table);
	ON_SCOPE_EXIT
	{
		Table->GetPackage()->SetDirtyFlag(false);
		FAssetRegistryModule::AssetDeleted(Table);
		IFileManager::Get().Delete(*Filename, false, false);
	};
	auto* Settings = GetMutableDefault<UNKMLocalizationSettings>();
	TGuardValue<FString> TableRoot(Settings->StringTableAssetRoot.Path, Root / TEXT("UnusedTables"));
	TGuardValue<TArray<FDirectoryPath>> DataRoots(Settings->DataTableAssetRoots, {{Root}});
	TGuardValue<FString> SourceRoot(Settings->AuthoringSourceRoot.Path, TEXT("Saved/NKMLocalization/DirectDataTests/") + Token + TEXT("/NoJSON"));
	TGuardValue<FString> Target(Settings->LocalizationTargetName, TEXT("DirectData_") + Token);
	TGuardValue<TArray<FNKMTextBindingProfile>> Profiles(Settings->TextBindingProfiles, {});
	FNKMLocalizationTextIndex Index;
	FNKMLocalizationResult Result;
	TestTrue(TEXT("DataTable-only index succeeds"), FNKMLocalizationTextIndexBuilder::Build(Index, Result));
	TestEqual(TEXT("No authoring JSON needed"), Index.Documents.Num(), 0);
	TestEqual(TEXT("Only FText columns collected, not FString or int"), Index.Entries.Num(), 2);
	TestTrue(TEXT("DataTable never becomes String Table sync input"), FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(Index).Tables.IsEmpty());
	TestTrue(TEXT("No profiles required for coverage"), FNKMTextBindingCoverageValidator::ValidateConfiguredProfiles(Result));
	for (const auto& Entry : Index.Entries)
	{
		TestTrue(TEXT("Direct origin recorded"), Entry.Origin == ENKMLocalizationTextOrigin::DataTable);
		TestTrue(TEXT("Source row location recorded"), Entry.MetaData.Contains(TEXT("RowName")) && Entry.MetaData.Contains(TEXT("Field")));
	}

	// Real native Gather/Export/Import/Compile against the saved table, isolated from the game target.
	const FString Output = TEXT("Saved/NKMLocalization/DirectDataTests/") + Token;
	const FString AbsoluteOutput = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Output);
	IFileManager::Get().MakeDirectory(*AbsoluteOutput, true);
	const FString Common = FString::Printf(TEXT("[CommonSettings]\nSourcePath=%s\nDestinationPath=%s\nNativeCulture=ko\nCulturesToGenerate=ko\nCulturesToGenerate=en\nManifestName=Fixture.manifest\nArchiveName=Fixture.archive\nPortableObjectName=Fixture.po\nResourceName=Fixture.locres\n\n"), *Output, *Output);
	FString ContentRoot = Root;
	ContentRoot.RemoveFromStart(TEXT("/Game/"));
	const FString Gather = Common + FString::Printf(TEXT("[GatherTextStep0]\nCommandletClass=GatherTextFromAssets\nIncludePathFilters=Content/%s/*\nPackageFileNameFilters=*.uasset\nShouldGatherFromEditorOnlyData=false\nSkipGatherCache=true\n\n[GatherTextStep1]\nCommandletClass=GenerateGatherManifest\n\n[GatherTextStep2]\nCommandletClass=GenerateGatherArchive\n\n[GatherTextStep3]\nCommandletClass=InternationalizationExport\nbExportLoc=true\nPOFormat=EPortableObjectFormat::Unreal\nLocalizedTextCollapseMode=ELocalizedTextCollapseMode::IdenticalTextIdAndSource\n"), *ContentRoot);
	const FString Executable = FPlatformProcess::GenerateApplicationPath(TEXT("UnrealEditor-Cmd"), EBuildConfiguration::Development);
	auto RunNative = [&](const FString& Name, const FString& ConfigText)
	{
		const FString ConfigPath = AbsoluteOutput / (Name + TEXT(".ini"));
		if (!FFileHelper::SaveStringToFile(ConfigText, *ConfigPath)) { AddError(TEXT("Could not save fixture config")); return false; }
		const FString Args = FString::Printf(TEXT("\"%s\" -run=GatherText -config=\"%s\" -unattended -NoCrashDialog -nop4 -NullRHI -nosound -abslog=\"%s\""), *FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath()), *ConfigPath, *(AbsoluteOutput / (Name + TEXT(".log"))));
		int32 ExitCode = -1;
		FPlatformProcess::ExecProcess(*Executable, *Args, &ExitCode, nullptr, nullptr);
		return TestEqual(*Name, ExitCode, 0);
	};
	if (!RunNative(TEXT("GatherExport"), Gather)) { return false; }
	FString PO;
	TestTrue(TEXT("PO generated without JSON or profiles"), FFileHelper::LoadFileToString(PO, *(AbsoluteOutput / TEXT("en/Fixture.po"))));
	FPortableObjectFormatDOM DOM;
	FText ParseError;
	if (!TestTrue(TEXT("Generated PO parses"), DOM.FromString(PO, &ParseError))) { return false; }
	int32 POCount = 0;
	for (auto It = DOM.GetEntriesIterator(); It; ++It)
	{
		if (It.Value()->MsgId.IsEmpty()) { continue; }
		++POCount;
		if (It.Value()->MsgId == TEXT("Sword")) { It.Value()->MsgStr = {TEXT("English Sword")}; }
	}
	TestEqual(TEXT("Both direct FTexts reach PO"), POCount, 2);
	TestTrue(TEXT("Generated PO identities overlay live DataTable index"), FNKMLocalizationTextIndexBuilder::ApplyPortableObjectString(TEXT("en"), DOM.ToString(), Index, Result, false));
	TestEqual(TEXT("Index sees partial translation"), Index.CultureSummaries.FindByPredicate([](const auto& C) { return C.Culture == TEXT("en"); })->Translated, 1);
	TestTrue(TEXT("Fixture translation saved"), FFileHelper::SaveStringToFile(DOM.ToString(), *(AbsoluteOutput / TEXT("en/Fixture.po"))));
	if (!RunNative(TEXT("ImportCompile"), Common + TEXT("[GatherTextStep0]\nCommandletClass=InternationalizationExport\nbImportLoc=true\nPOFormat=EPortableObjectFormat::Unreal\nLocalizedTextCollapseMode=ELocalizedTextCollapseMode::IdenticalTextIdAndSource\n\n[GatherTextStep1]\nCommandletClass=GenerateTextLocalizationResource\n"))) { return false; }
	FTextLocalizationResource Resource;
	TestTrue(TEXT("English LocRes loads"), Resource.LoadFromFile(AbsoluteOutput / TEXT("en/Fixture.locres"), 0));
	for (const auto& Entry : Index.Entries)
	{
		if (Entry.SourceString != TEXT("Sword")) { continue; }
		const auto* Compiled = Resource.Entries.Find(FTextId(FTextKey(Entry.Namespace), FTextKey(Entry.Key)));
		if (TestNotNull(TEXT("Translated direct FText compiled"), Compiled))
		{ TestEqual(TEXT("English translation compiled despite untranslated peer"), *Compiled->LocalizedString, FString(TEXT("English Sword"))); }
	}
	TestTrue(TEXT("Changed source reimports"), Table->CreateTableFromCSVString(TEXT("Name,SourceName,SourceDescription,RecordId\n1001,Code,Long Sword,1\n1002,Code2,Shield,2\n")).IsEmpty());
	FNKMLocalizationTextIndex Changed;
	Changed.Target = Index.Target;
	Changed.NativeCulture = TEXT("ko");
	FNKMLocalizationResult ChangedResult;
	TestTrue(TEXT("Changed source indexes"), FNKMLocalizationTextIndexBuilder::AddDataTable(Table, Changed, ChangedResult));
	FNKMLocalizationTextIndexBuilder::ApplyPortableObjectString(TEXT("en"), DOM.ToString(), Changed, ChangedResult, false);
	TestEqual(TEXT("Old translation requires review after source change"), Changed.CultureSummaries.FindByPredicate([](const auto& C) { return C.Culture == TEXT("en"); })->Stale, 1);
	return true;
}

#endif
