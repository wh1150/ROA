#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/TextLocalizationResource.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationTextIndex.h"
#include "NKMTextBindingCoverageValidator.h"
#include "NKMTextRef.h"

// Run after Build All: this audit only reads the project's current sources and outputs.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNKMLocalizationProjectOutputsTest,
	"NKM.Localization.Project.CurrentBuildOutputs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMLocalizationProjectOutputsTest::RunTest(const FString& Parameters)
{
	FNKMLocalizationTextIndex Index;
	FNKMLocalizationResult Result;
	if (!TestTrue(TEXT("Project index builds"), FNKMLocalizationTextIndexBuilder::Build(Index, Result)))
	{
		return false;
	}
	TestTrue(TEXT("Project has collected texts"), !Index.Entries.IsEmpty());
	FNKMLocalizationResult Coverage;
	TestTrue(TEXT("Configured record providers cover their authored keys"),
		FNKMTextBindingCoverageValidator::ValidateConfiguredProfiles(Coverage));

	for (const FNKMLocalizationIndexedText& Entry : Index.Entries)
	{
		if (Entry.AssetPath.IsEmpty() || Entry.Origin == ENKMLocalizationTextOrigin::DataTable) { continue; } // Direct FText has no String Table.
		const FString ObjectPath = Entry.AssetPath.Contains(TEXT(".")) ? Entry.AssetPath
			: Entry.AssetPath + TEXT(".") + FPackageName::GetShortName(Entry.AssetPath);
		const UStringTable* Table = LoadObject<UStringTable>(nullptr, *ObjectPath);
		if (!TestNotNull(*ObjectPath, Table)) { continue; }
		FString Source;
		TestTrue(*FString::Printf(TEXT("Table contains %s::%s"), *Entry.Namespace, *Entry.Key),
			Table->GetStringTable()->GetSourceString(Entry.Key, Source));
		TestEqual(TEXT("Table source matches authoring index"), Source, Entry.SourceString);
		TestEqual(TEXT("Table namespace matches PO identity"), Table->GetStringTable()->GetNamespace(), Entry.Namespace);
		TestEqual(TEXT("Runtime table reference resolves the original source"),
			FNKMTextRef(FName(*ObjectPath), Entry.Key).Resolve().BuildSourceString(), Entry.SourceString);
		const FString* Profile = Entry.MetaData.Find(TEXT("BindingProfile"));
		const FString* Record = Entry.MetaData.Find(TEXT("RecordId"));
		const FString* Field = Entry.MetaData.Find(TEXT("Field"));
		if (Profile && Record && Field)
		{
			FText BoundText;
			TestTrue(TEXT("Runtime Binding Profile resolves a preloaded field"),
				UNKMLocalizationTextLibrary::TryResolveBoundText(FName(**Profile), FName(**Record), FName(**Field), BoundText));
			TestEqual(TEXT("Bound field source matches authoring index"), BoundText.BuildSourceString(), Entry.SourceString);
		}
	}

	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	for (const FString& Culture : Settings->SupportedCultures)
	{
		FTextLocalizationResource Resource;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(),
			Settings->GetNormalizedLocalizationTargetRoot() / Culture / (Index.Target + TEXT(".locres")));
		if (!TestTrue(*FString::Printf(TEXT("LocRes loads: %s"), *Path), Resource.LoadFromFile(Path, 0))) { continue; }
		int32 Translated = 0;
		int32 Missing = 0;
		for (const FNKMLocalizationIndexedText& Entry : Index.Entries)
		{
			const auto* Compiled = Resource.Entries.Find(FTextId(FTextKey(Entry.Namespace), FTextKey(Entry.Key)));
			const bool bNative = Culture == Index.NativeCulture;
			const auto* Translation = Entry.Translations.FindByPredicate([&](const auto& Value) { return Value.Culture == Culture; });
			const bool bTranslated = Translation && Translation->State == ENKMLocalizationTranslationState::Translated;
			if (bNative || bTranslated)
			{
				if (!TestNotNull(*FString::Printf(TEXT("Compiled identity %s/%s::%s"), *Culture, *Entry.Namespace, *Entry.Key), Compiled)) { continue; }
				TestEqual(TEXT("Compiled source hash is current"), Compiled->SourceStringHash, FTextLocalizationResource::HashString(Entry.SourceString));
				TestEqual(TEXT("Compiled text matches PO/native text"), *Compiled->LocalizedString,
					bNative ? Entry.SourceString : Translation->Translation);
				if (bTranslated) { ++Translated; }
			}
			else if (Translation && Translation->State == ENKMLocalizationTranslationState::Missing)
			{
				++Missing; // Untranslated entries are allowed; they must not fail the build.
			}
		}
		AddInfo(FString::Printf(TEXT("%s: %d current translated entries, %d untranslated entries"), *Culture, Translated, Missing));
	}
	AddInfo(FString::Printf(TEXT("Audited %d sources and %d indexed texts without modifying project data"), Index.Documents.Num(), Index.Entries.Num()));
	return true;
}

#endif
