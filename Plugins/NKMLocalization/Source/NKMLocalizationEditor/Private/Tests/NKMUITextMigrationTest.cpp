#if WITH_DEV_AUTOMATION_TESTS

#include "NKMUITextMigration.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationTextIndex.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Components/TextBlock.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMUITextMigrationTest,
	"NKM.Localization.Migration.UIWidgetTextToStringTable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMUITextMigrationTest::RunTest(const FString& Parameters)
{
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString PackageRoot = TEXT("/Game/__NKMUITextMigrationTest_G") + Token;
	UNKMLocalizationSettings* Settings = GetMutableDefault<UNKMLocalizationSettings>();
	TGuardValue<FString> TableRoot(Settings->StringTableAssetRoot.Path, PackageRoot);
	TGuardValue<FString> SourceRoot(Settings->AuthoringSourceRoot.Path, TEXT("Saved/NKMLocalization/Tests/UI_G") + Token);
	const FString TableId = Settings->TableIdPrefix.IsEmpty() ? TEXT("UITest") : Settings->TableIdPrefix + TEXT(".UITest");
	const FString TablePackage = Settings->MakeConventionalTablePackagePath(FName(*TableId));
	const FString Source = Settings->AuthoringSourceRoot.Path / TEXT("UI.json");
	UPackage* Package = CreatePackage(*(PackageRoot / TEXT("WBP_Test")));
	UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(UUserWidget::StaticClass(),
		Package, TEXT("WBP_Test"), BPTYPE_Normal, UWidgetBlueprint::StaticClass(), UWidgetBlueprintGeneratedClass::StaticClass()));
	if (!TestNotNull(TEXT("Isolated Widget Blueprint created"), Blueprint)) { return false; }
	UTextBlock* Widget = Blueprint->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Greeting"));
	Widget->SetText(FText::ChangeKey(TEXT("UI.Automation"), TEXT("Greeting"), FText::FromString(TEXT("Hello"))));
	Blueprint->WidgetTree->RootWidget = Widget;
	FEdGraphPinType VariableType;
	VariableType.PinCategory = TEXT("text");
	FString DefaultText;
	FTextStringHelper::WriteToBuffer(DefaultText, FText::FromString(TEXT("Default greeting")));
	FBlueprintEditorUtils::AddMemberVariable(Blueprint, TEXT("GreetingDefault"), VariableType, DefaultText);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	FAssetRegistryModule::AssetCreated(Blueprint);
	const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	TestTrue(TEXT("Fixture saved"), UPackage::SavePackage(Package, Blueprint, *Filename, Args));
	FNKMUITextMigrationPlan Plan;
	FString Error;
	const bool bScanned = FNKMUITextMigration::Scan(PackageRoot, {}, TableId, TablePackage, Plan, Error);
	TestTrue(TEXT("Preview finds fixture text"), bScanned);
	if (!bScanned) { AddError(Error); }
	if (bScanned)
	{
		TestEqual(TEXT("Widget and user default detected"), Plan.Entries.Num(), 2);
		TestFalse(TEXT("Preview does not relink widgets"), Widget->GetText().IsFromStringTable());
		FString BackupRoot;
		const bool bApplied = FNKMUITextMigration::Apply(Plan, BackupRoot, Error);
		TestTrue(TEXT("Migration applies and saves"), bApplied);
		if (!bApplied) { AddError(Error); }
		if (bApplied)
		{
			TestFalse(TEXT("Standalone UI migration creates no authoring JSON"), FPaths::FileExists(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Source)));
			TestTrue(TEXT("Widget FText uses String Table"), Widget->GetText().IsFromStringTable());
			FTextProperty* DefaultProperty = FindFProperty<FTextProperty>(Blueprint->GeneratedClass, TEXT("GreetingDefault"));
			TestTrue(TEXT("Blueprint default survives compilation as a table reference"), DefaultProperty
				&& DefaultProperty->GetPropertyValue_InContainer(Blueprint->GeneratedClass->GetDefaultObject()).IsFromStringTable());
			TestEqual(TEXT("Linked text preserves source"), Widget->GetText().ToString(), FString(TEXT("Hello")));
			FNKMLocalizationTextIndex Index;
			FNKMLocalizationResult IndexResult;
			TestTrue(TEXT("UI-only project indexes without JSON or profiles"), FNKMLocalizationTextIndexBuilder::Build(Index, IndexResult));
			TestEqual(TEXT("UI-only source document count is zero"), Index.Documents.Num(), 0);
			TestEqual(TEXT("Migrated standalone texts both indexed"), Index.Entries.Num(), 2);
			TestTrue(TEXT("Standalone UI table excluded from generated sync"), FNKMLocalizationTextIndexBuilder::MakeMergedSourceDocument(Index).Tables.IsEmpty());
			FNKMUITextMigrationPlan Repeat;
			TestFalse(TEXT("Already linked widgets are not migrated twice"), FNKMUITextMigration::Scan(PackageRoot, {}, TableId, TablePackage, Repeat, Error));
		}
	}
	// Remove only the two fixture packages created under this unique test root; retain Saved evidence.
	Package->SetDirtyFlag(false);
	IFileManager::Get().Delete(*Filename, false, false);
	FAssetRegistryModule::AssetDeleted(Blueprint);
	const FString TableFilename = FPackageName::LongPackageNameToFilename(TablePackage, FPackageName::GetAssetPackageExtension());
	IFileManager::Get().Delete(*TableFilename, false, false);
	if (UObject* Table = FindObject<UObject>(nullptr, *(TablePackage + TEXT(".") + FPackageName::GetLongPackageAssetName(TablePackage))))
	{
		FAssetRegistryModule::AssetDeleted(Table);
		Table->GetPackage()->SetDirtyFlag(false);
	}
	return true;
}

#endif
