#include "NKMUITextMigration.h"
#include "NKMLocalizationTargetLock.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Widget.h"
#include "Internationalization/Text.h"
#include "Internationalization/TextNamespaceUtil.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationSourceReader.h"
#include "NKMLocalizationSourceWriter.h"
#include "NKMLocalizationValidator.h"
#include "NKMStringTableSynchronizer.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"
#include "Blueprint/BlueprintExtension.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "NKMLocalizationTextIndex.h"

namespace
{
	FString SafeSegment(FString Value)
	{
		for (TCHAR& Character : Value)
		{
			if (!((Character >= 'a' && Character <= 'z') || (Character >= 'A' && Character <= 'Z')
				|| (Character >= '0' && Character <= '9') || Character == '_')) { Character = '_'; }
		}
		return TEXT("S_") + Value;
	}

	FString Diagnostics(const FNKMLocalizationResult& Result)
	{
		TArray<FString> Lines;
		for (const auto& Diagnostic : Result.Diagnostics) { Lines.Add(Diagnostic.ToString()); }
		return FString::Join(Lines, TEXT("\n"));
	}
}

bool FNKMUITextMigration::Scan(const FString& AssetRoot, const FString& InJsonPath, const FString& TableId,
	const FString& TableAssetPath, FNKMUITextMigrationPlan& Plan, FString& Error)
{
	Plan = FNKMUITextMigrationPlan();
	Error.Reset();
	const auto* Settings = GetDefault<UNKMLocalizationSettings>();
	Plan.bStandaloneTable = InJsonPath.IsEmpty();
	Plan.JsonPath = FPaths::ConvertRelativePathToFull(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()), InJsonPath);
	FPaths::NormalizeFilename(Plan.JsonPath);
	FPaths::CollapseRelativeDirectories(Plan.JsonPath);
	Plan.TableId = TableId;
	Plan.TableAssetPath = TableAssetPath;
	const FString SourceRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Settings->GetNormalizedAuthoringSourceRoot());
	if (!AssetRoot.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidLongPackageName(AssetRoot)
		|| (!Plan.bStandaloneTable && (!FPaths::IsUnderDirectory(Plan.JsonPath, SourceRoot) || FPaths::GetExtension(Plan.JsonPath) != TEXT("json"))))
	{ Error = TEXT("Select a /Game asset folder and a .json under the registered authoring source root."); return false; }
	FNKMLocalizationResult Result;
	FNKMLocalizationFileChange SourceChange;
	SourceChange.Path = Plan.JsonPath;
	if (!Plan.bStandaloneTable && IFileManager::Get().FileExists(*Plan.JsonPath))
	{
		if (!FFileHelper::LoadFileToString(SourceChange.Original, *Plan.JsonPath)
			|| !FNKMLocalizationSourceReader::LoadFile(Plan.JsonPath, {}, Plan.Document, Result))
		{ Error = Diagnostics(Result); return false; }
	}
	else
	{
		Plan.Document.Target = Settings->LocalizationTargetName;
		Plan.Document.NativeCulture = Settings->NativeCulture;
	}
	FNKMLocalizationTable* Table = Plan.Document.Tables.FindByPredicate([&](const auto& Item) { return Item.Id == TableId; });
	if (!Table)
	{
		Table = &Plan.Document.Tables.AddDefaulted_GetRef();
		Table->Id = TableId;
		Table->AssetPath = TableAssetPath;
	}
	if (Table->AssetPath != TableAssetPath) { Error = TEXT("Existing JSON table targets a different asset. Choose another table or source."); return false; }
	Table->bStandalone = Plan.bStandaloneTable;
	if (Plan.bStandaloneTable)
	{
		FNKMLocalizationTextIndex Index;
		if (!FNKMLocalizationTextIndexBuilder::Build(Index, Result)) { Error = Diagnostics(Result); return false; }
		for (const auto& Source : Index.Documents)
		{
			if (Source.Document.Tables.ContainsByPredicate([&](const auto& Existing) { return Existing.AssetPath == TableAssetPath; }))
			{ Error = TEXT("This table is JSON-owned. Choose a standalone table; no ownership is changed automatically."); return false; }
		}
		if (FPackageName::DoesPackageExist(TableAssetPath))
		{
			UStringTable* Existing = LoadObject<UStringTable>(nullptr, *(TableAssetPath + TEXT(".") + FPackageName::GetLongPackageAssetName(TableAssetPath)));
			if (!Existing || Existing->GetStringTable()->GetNamespace() != TableId)
			{ Error = TEXT("Existing destination must be a String Table with the selected namespace."); return false; }
			Existing->GetStringTable()->EnumerateSourceStrings([&](const FString& Key, const FString& Source)
			{
				FNKMLocalizationEntry Entry{Key, Source, {}};
				Existing->GetStringTable()->EnumerateMetaData(Key, [&](FName Name, const FString& Value) { Entry.MetaData.Add(Name, Value); return true; });
				Table->Entries.Add(MoveTemp(Entry)); return true;
			});
		}
	}
	TArray<FAssetData> Assets;
	FARFilter Filter;
	Filter.PackagePaths.Add(*AssetRoot);
	Filter.ClassPaths.Add(UWidgetBlueprint::StaticClass()->GetClassPathName());
	Filter.bRecursivePaths = true;
	Filter.bRecursiveClasses = true;
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetAssets(Filter, Assets);
	TArray<FNKMTextIdentityRedirect> Redirects;
	for (const auto& Asset : Assets)
	{
		UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(Asset.GetAsset());
		if (!Blueprint || !Blueprint->WidgetTree || !Blueprint->GeneratedClass || Blueprint->GetPackage()->IsDirty()
			|| (Blueprint->Status != BS_UpToDate && Blueprint->Status != BS_UpToDateWithWarnings))
		{ Plan.Skipped.Add(Asset.GetObjectPathString() + TEXT(": missing compiled class/tree or unsaved changes; save/compile first.")); continue; }
		bool bHasMVVM = false;
		for (const auto& Extension : Blueprint->GetExtensions())
		{
			if (Extension && Extension->GetClass()->GetName().Contains(TEXT("MVVM"))) { bHasMVVM = true; break; }
		}
		if (bHasMVVM)
		{ Plan.Skipped.Add(Asset.GetObjectPathString() + TEXT(": MVVM view bindings require explicit review; Blueprint excluded.")); continue; }
		const int32 EntryCountBefore = Plan.Entries.Num();
		auto Collect = [&](UObject* Owner, const bool bVariables)
		{
			for (TFieldIterator<FTextProperty> It(Owner->GetClass()); It; ++It)
			{
				FTextProperty* Property = *It;
				if (Property->HasAnyPropertyFlags(CPF_Transient | CPF_Deprecated)) { continue; }
				const bool bBound = Blueprint->Bindings.ContainsByPredicate([&](const FDelegateEditorBinding& Binding)
				{ return Binding.ObjectName == Owner->GetName() && Binding.PropertyName == Property->GetFName(); });
				const int32 VariableIndex = FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, Property->GetFName());
				if (bVariables && VariableIndex == INDEX_NONE) { continue; }
				const FText Text = Property->GetPropertyValue_InContainer(Owner);
				if (Text.IsEmpty() || Text.IsCultureInvariant() || Text.IsFromStringTable()) { continue; }
				if (bBound)
				{ Plan.Skipped.Add(Owner->GetPathName() + TEXT(".") + Property->GetName() + TEXT(": dynamic binding")); continue; }
				const FString* Source = FTextInspector::GetSourceString(Text);
				if (!Source || Source->IsEmpty()) { continue; }
				FNKMUITextMigrationEntry Entry;
				Entry.Blueprint = Blueprint;
				Entry.Owner = Owner;
				Entry.OwnerSnapshot = Owner;
				Entry.PropertyName = Property->GetFName();
				Entry.Property = Property;
				Entry.Original = Text;
				Entry.Source = *Source;
				Entry.bBlueprintVariable = bVariables;
				if (bVariables) { Entry.OriginalVariableDefault = Blueprint->NewVariables[VariableIndex].DefaultValue; }
				Entry.Key = TEXT("Widget.G") + Blueprint->GetBlueprintGuid().ToString(EGuidFormats::Digits)
					+ TEXT(".") + SafeSegment(bVariables ? TEXT("Defaults") : Owner->GetName()) + TEXT(".") + SafeSegment(Property->GetName());
				const auto* Existing = Table->Entries.FindByPredicate([&](const auto& Item) { return Item.Key.Equals(Entry.Key, ESearchCase::IgnoreCase); });
				if (Existing && (Existing->Key != Entry.Key || Existing->SourceString != Entry.Source))
				{ Error = TEXT("Conflicting UI text key: ") + Entry.Key; return; }
				if (!Existing)
				{
					FNKMLocalizationEntry& Added = Table->Entries.AddDefaulted_GetRef();
					Added.Key = Entry.Key;
					Added.SourceString = Entry.Source;
					Added.MetaData.Add(TEXT("WidgetAsset"), Blueprint->GetPathName());
					Added.MetaData.Add(TEXT("Property"), Owner->GetName() + TEXT(".") + Property->GetName());
				}
				const auto Namespace = FTextInspector::GetNamespace(Text);
				const auto Key = FTextInspector::GetKey(Text);
				if (Namespace.IsSet() && Key.IsSet()) { Redirects.Add({TextNamespaceUtil::StripPackageNamespace(Namespace.GetValue()), Key.GetValue(), TableId, Entry.Key, Entry.Source}); }
				Plan.Entries.Add(MoveTemp(Entry));
			}
		};
		TArray<UWidget*> Widgets;
		Blueprint->WidgetTree->GetAllWidgets(Widgets);
		for (UWidget* Widget : Widgets) { Collect(Widget, false); if (!Error.IsEmpty()) { return false; } }
		Collect(Blueprint->GeneratedClass->GetDefaultObject(), true);
		if (!Error.IsEmpty()) { return false; }
		if (Plan.Entries.Num() > EntryCountBefore) { Plan.Blueprints.Emplace(Blueprint); }
	}
	if (Plan.Entries.IsEmpty())
	{
		Error = TEXT("No supported editable UI FText found. Already-linked, empty and invariant texts are skipped; bound text and graph literals are not rewritten.\n")
			+ FString::Join(Plan.Skipped, TEXT("\n"));
		return false;
	}
	if (!FNKMLocalizationValidator::Validate(Plan.Document, Result)
		|| !FNKMLocalizationSourceWriter::SerializeStructuredJson(Plan.Document, SourceChange.Updated, Result))
	{ Error = Diagnostics(Result); return false; }
	if (!Plan.bStandaloneTable) { Plan.FileChanges.Add(MoveTemp(SourceChange)); }
	const FString TargetRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Settings->GetNormalizedLocalizationTargetRoot());
	if (!FNKMTextIdentityMigration::Plan(TargetRoot, Redirects, Plan.FileChanges, Error)) { return false; }
	TArray<FNKMStringTableDiff> Diffs;
	FNKMLocalizationDocument TableDocument;
	TableDocument.Target = Plan.Document.Target;
	TableDocument.NativeCulture = Plan.Document.NativeCulture;
	TableDocument.Tables.Add(*Table);
	if (!FNKMStringTableSynchronizer::Preview(TableDocument, Diffs, Result)) { Error = Diagnostics(Result); return false; }
	for (const auto& Diff : Diffs)
	{
		if (Diff.Removed > 0 || (Diff.bNamespaceChanged && FPackageName::DoesPackageExist(TableAssetPath)))
		{ Error = TEXT("Chosen JSON does not own all existing String Table entries/namespace. Select its authoritative JSON or a new table; no entries will be removed."); return false; }
	}
	Plan.Summary = FString::Printf(TEXT("%d FText property/default(s), %d Widget Blueprint(s), %d JSON/translation file(s).\nTable: %s\nSource: %s\n\n"),
		Plan.Entries.Num(), Plan.Blueprints.Num(), Plan.FileChanges.Num(), *TableAssetPath, *Plan.JsonPath);
	for (const auto& Entry : Plan.Entries)
	{ Plan.Summary += Entry.Owner->GetPathName() + TEXT(".") + Entry.Property->GetName() + TEXT(" → ") + Entry.Key + TEXT("\n"); }
	for (const auto& Skipped : Plan.Skipped) { Plan.Summary += TEXT("SKIP: ") + Skipped + TEXT("\n"); }
	return true;
}

bool FNKMUITextMigration::Apply(FNKMUITextMigrationPlan& Plan, FString& BackupRoot, FString& Error)
{
	FNKMLocalizationTargetLock TargetLock;
	if (!TargetLock.Acquire(Error)) { return false; }
	if (Plan.Entries.IsEmpty()) { Error = TEXT("Run Scan / Preview first."); return false; }
	const FString CurrentSourceRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(),
		GetDefault<UNKMLocalizationSettings>()->GetNormalizedAuthoringSourceRoot());
	if (!Plan.bStandaloneTable && !FPaths::IsUnderDirectory(Plan.JsonPath, CurrentSourceRoot))
	{ Error = TEXT("Authoring source root changed after preview; scan again."); return false; }
	if (Plan.bStandaloneTable)
	{
		FNKMLocalizationTextIndex Index;
		FNKMLocalizationResult OwnershipResult;
		if (!FNKMLocalizationTextIndexBuilder::Build(Index, OwnershipResult)) { Error = Diagnostics(OwnershipResult); return false; }
		for (const auto& Source : Index.Documents)
		{
			if (Source.Document.Tables.ContainsByPredicate([&](const auto& Table) { return Table.AssetPath == Plan.TableAssetPath; }))
			{ Error = TEXT("Destination became JSON-owned after preview; scan again."); return false; }
		}
	}
	for (const auto& Entry : Plan.Entries)
	{
		if (Entry.OwnerSnapshot.Get() != Entry.Owner || Entry.Blueprint->GetPackage()->IsDirty()
			|| FindFProperty<FTextProperty>(Entry.Owner->GetClass(), Entry.PropertyName) != Entry.Property
			|| !Entry.Property->GetPropertyValue_InContainer(Entry.Owner).IdenticalTo(Entry.Original))
		{ Error = TEXT("Widget Blueprint changed after preview; save and scan again."); return false; }
		if (Entry.bBlueprintVariable)
		{
			const int32 Index = FBlueprintEditorUtils::FindNewVariableIndex(Entry.Blueprint, Entry.PropertyName);
			if (Index == INDEX_NONE || Entry.Blueprint->NewVariables[Index].DefaultValue != Entry.OriginalVariableDefault)
			{ Error = TEXT("Blueprint variable default changed after preview; scan again."); return false; }
		}
	}
	FNKMLocalizationResult Result;
	TArray<FNKMStringTableDiff> Diffs;
	FNKMLocalizationDocument TableDocument;
	TableDocument.Target = Plan.Document.Target;
	TableDocument.NativeCulture = Plan.Document.NativeCulture;
	const auto* DesiredTable = Plan.Document.Tables.FindByPredicate([&](const auto& Table) { return Table.Id == Plan.TableId; });
	if (!DesiredTable) { Error = TEXT("Migration table is missing. Rescan."); return false; }
	TableDocument.Tables.Add(*DesiredTable);
	if (!FNKMLocalizationValidator::Validate(Plan.Document, Result)
		|| !FNKMStringTableSynchronizer::Preview(TableDocument, Diffs, Result))
	{ Error = Diagnostics(Result); return false; }
	for (const auto& Diff : Diffs)
	{
		if (Diff.Removed > 0 || (Diff.bNamespaceChanged && FPackageName::DoesPackageExist(Plan.TableAssetPath)))
		{ Error = TEXT("String Table changed after preview; scan again. Nothing was changed."); return false; }
	}
	BackupRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("NKMLocalization/UIBackups") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	IFileManager::Get().MakeDirectory(*BackupRoot, true);
	TArray<UObject*> Assets;
	for (const auto& Blueprint : Plan.Blueprints) { Assets.Add(Blueprint.Get()); }
	for (const auto& Table : Plan.Document.Tables)
	{
		if (Table.Id != Plan.TableId || !FPackageName::DoesPackageExist(Table.AssetPath)) { continue; }
		if (UObject* Existing = LoadObject<UObject>(nullptr, *(Table.AssetPath + TEXT(".") + FPackageName::GetLongPackageAssetName(Table.AssetPath)))) { Assets.Add(Existing); }
	}
	FString Inventory;
	for (int32 Index = 0; Index < Assets.Num(); ++Index)
	{
		const FString Filename = FPackageName::LongPackageNameToFilename(Assets[Index]->GetPackage()->GetName(), FPackageName::GetAssetPackageExtension());
		if (Assets[Index]->GetPackage()->IsDirty() || IFileManager::Get().IsReadOnly(*Filename)
			|| IFileManager::Get().Copy(*(BackupRoot / (FString::FromInt(Index) + TEXT(".uasset"))), *Filename, false, false) != COPY_OK)
		{ Error = TEXT("Save/check out assets before applying. Could not back up: ") + Filename; return false; }
		Inventory += FString::Printf(TEXT("%d.uasset: %s\n"), Index, *Filename);
	}
	if (!FFileHelper::SaveStringToFile(Inventory, *(BackupRoot / TEXT("Files.txt")))) { Error = TEXT("Could not save asset backup inventory."); return false; }
	FString TextBackup;
	if (!FNKMTextIdentityMigration::Apply(Plan.FileChanges, TextBackup, Error)) { return false; }
	FFileHelper::SaveStringToFile(TextBackup, *(BackupRoot / TEXT("TextBackups.txt")));
	Diffs.Reset();
	if (!FNKMStringTableSynchronizer::Sync(TableDocument, Diffs, Result))
	{ Error = Diagnostics(Result) + TEXT("\nRecovery backups: ") + BackupRoot; return false; }
	const FName RuntimeTableId(*(Plan.TableAssetPath + TEXT(".") + FPackageName::GetLongPackageAssetName(Plan.TableAssetPath)));
	for (const auto& Entry : Plan.Entries)
	{
		Entry.Owner->Modify();
		const FText Linked = FText::FromStringTable(RuntimeTableId, Entry.Key);
		Entry.Property->SetPropertyValue_InContainer(Entry.Owner, Linked);
		if (Entry.bBlueprintVariable)
		{
			const int32 Index = FBlueprintEditorUtils::FindNewVariableIndex(Entry.Blueprint, Entry.Property->GetFName());
			Entry.Blueprint->NewVariables[Index].DefaultValue.Reset();
			FTextStringHelper::WriteToBuffer(Entry.Blueprint->NewVariables[Index].DefaultValue, Linked);
		}
	}
	for (const auto& Blueprint : Plan.Blueprints)
	{
		FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint.Get());
		FKismetEditorUtilities::CompileBlueprint(Blueprint.Get());
		if (Blueprint->Status == BS_Error)
		{ Error = TEXT("Widget Blueprint compile failed. Recover assets/text files from: ") + BackupRoot; return false; }
		const FString Filename = FPackageName::LongPackageNameToFilename(Blueprint->GetPackage()->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		if (!UPackage::SavePackage(Blueprint->GetPackage(), Blueprint.Get(), *Filename, Args))
		{ Error = TEXT("Widget Blueprint save failed. Recovery backups: ") + BackupRoot; return false; }
	}
	Plan.Entries.Reset();
	return true;
}
