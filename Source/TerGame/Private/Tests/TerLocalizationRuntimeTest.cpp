#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/DataTable.h"
#include "Items/TerItemRowData.h"
#include "NKMLocalizationSettings.h"
#include "NKMTextRef.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/Culture.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Internationalization/TextLocalizationResource.h"

class FTerLocalizationRuntimeLoad : public IAutomationLatentCommand
{
public:
	FTerLocalizationRuntimeLoad(FAutomationTestBase* InTest, TArray<FSoftObjectPath> InPaths)
		: Test(InTest), Paths(MoveTemp(InPaths)), Started(FPlatformTime::Seconds())
	{
		Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);
	}
	virtual bool Update() override
	{
		if (Handle.IsValid() && !Handle->HasLoadCompleted())
		{
			if (FPlatformTime::Seconds() - Started < 60.0) { return false; }
			Test->AddError(TEXT("Localization asset async load timed out"));
			Handle->CancelHandle();
			return true;
		}
		Test->TestTrue(TEXT("Localization assets scheduled asynchronously"), Handle.IsValid());
		auto& Internationalization = FInternationalization::Get();
		const FString PreviousCulture = Internationalization.GetCurrentCulture()->GetName();
		ON_SCOPE_EXIT { Internationalization.SetCurrentCulture(PreviousCulture); FTextLocalizationManager::Get().RefreshResources(); };
		const auto* Settings = GetDefault<UNKMLocalizationSettings>();
		for (const FString& Culture : Settings->SupportedCultures)
		{
			Test->TestTrue(*FString::Printf(TEXT("Switch culture %s"), *Culture), Internationalization.SetCurrentCulture(Culture));
			FTextLocalizationResource Resource;
			const FString LocResPath = FPaths::ProjectDir() / Settings->GetNormalizedLocalizationTargetRoot() / Culture / (Settings->LocalizationTargetName + TEXT(".locres"));
			Test->TestTrue(*FString::Printf(TEXT("Staged LocRes exists for %s"), *Culture), Resource.LoadFromFile(LocResPath, 0));
			for (const FSoftObjectPath& Path : Paths)
			{
				UObject* Asset = Path.ResolveObject();
				if (!Test->TestNotNull(*Path.ToString(), Asset)) { continue; }
				if (const UStringTable* Table = Cast<UStringTable>(Asset))
				{
					Table->GetStringTable()->EnumerateSourceStrings([&](const FString& Key, const FString& Source)
					{
						const FText Text = FNKMTextRef(FName(*Path.ToString()), Key).Resolve();
						Test->TestEqual(TEXT("Loaded table runtime source remains intact"), Text.BuildSourceString(), Source);
						const auto* Entry = Resource.Entries.Find(FTextId(FTextKey(Table->GetStringTable()->GetNamespace()), FTextKey(Key)));
						// No resource override: this checks the game's automatically loaded localization target.
						Test->TestEqual(TEXT("Culture resolves compiled translation or native fallback"), Text.ToString(), Entry ? *Entry->LocalizedString : Source);
						return true;
					});
				}
				else if (const UDataTable* DataTable = Cast<UDataTable>(Asset); DataTable && DataTable->GetRowStruct() == FTerItemCommonRow::StaticStruct())
				{
					for (const auto& Row : DataTable->GetRowMap())
					{
						const auto* Item = reinterpret_cast<const FTerItemCommonRow*>(Row.Value);
						for (const FText* Text : {&Item->DisplayName, &Item->Description, &Item->HelpText})
						{
							if (Text->IsEmpty()) { continue; }
							const auto Namespace = FTextInspector::GetNamespace(*Text);
							const auto Key = FTextInspector::GetKey(*Text);
							Test->TestTrue(TEXT("Cooked item text retains its identity"), Namespace.IsSet() && Key.IsSet());
							const auto* Entry = Namespace.IsSet() && Key.IsSet() ? Resource.Entries.Find(FTextId(FTextKey(Namespace.GetValue()), FTextKey(Key.GetValue()))) : nullptr;
							Test->TestEqual(TEXT("DataTable display resolves compiled text or fallback"), Text->ToString(), Entry ? *Entry->LocalizedString : Text->BuildSourceString());
						}
					}
				}
			}
			const FText Untranslated = NSLOCTEXT("Ter.Localization.Runtime.UntranslatedFixture", "NoPOEntry", "Native fallback");
			Test->TestEqual(TEXT("Missing translation falls back without blocking language switch"), Untranslated.ToString(), FString(TEXT("Native fallback")));
		}
		return true;
	}
private:
	FAutomationTestBase* Test;
	TArray<FSoftObjectPath> Paths;
	TSharedPtr<FStreamableHandle> Handle;
	double Started;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLocalizationRuntimeTest,
	"Ter.Localization.Runtime.CultureAndAssetLoads",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTerLocalizationRuntimeTest::RunTest(const FString& Parameters)
{
	const auto* Settings = GetDefault<UNKMLocalizationSettings>();
	FARFilter Filter;
	for (const FString& Root : Settings->GetGatherAssetRoots()) { Filter.PackagePaths.Add(*Root); }
	Filter.ClassPaths = {UStringTable::StaticClass()->GetClassPathName(), UDataTable::StaticClass()->GetClassPathName()};
	Filter.bRecursivePaths = true;
	Filter.bRecursiveClasses = true;
	TArray<FAssetData> Assets;
	FAssetRegistryModule::GetRegistry().GetAssets(Filter, Assets);
	TArray<FSoftObjectPath> Paths;
	for (const auto& Asset : Assets) { Paths.AddUnique(Asset.GetSoftObjectPath()); }
	if (!TestTrue(TEXT("Game asset registry contains localization assets"), !Paths.IsEmpty())) { return false; }
	ADD_LATENT_AUTOMATION_COMMAND(FTerLocalizationRuntimeLoad(this, MoveTemp(Paths)));
	return true;
}

#endif
