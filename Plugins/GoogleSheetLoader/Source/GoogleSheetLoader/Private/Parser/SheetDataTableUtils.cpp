#include "Parser/SheetDataTableUtils.h"
#include "Internationalization/Text.h"
#include "Internationalization/TextNamespaceUtil.h"
#include "Internationalization/TextPackageNamespaceUtil.h"
#include "Internationalization/StabilizeLocalizationKeys.h"
#include "UObject/UnrealType.h"
#include "UObject/Package.h"

namespace
{
	void PreserveTextKeys(const UStruct* Struct, void* NewData, const void* OldData, const FString& NativeNamespace = FString(), const FString& KeyRoot = FString())
	{
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			FProperty* Property = *It;
			for (int32 Index = 0; Index < Property->ArrayDim; ++Index)
			{
				void* NewValue = Property->ContainerPtrToValuePtr<void>(NewData, Index);
				const void* OldValue = Property->ContainerPtrToValuePtr<void>(OldData, Index);
				if (FTextProperty* TextProperty = CastField<FTextProperty>(Property))
				{
					FText NewText = TextProperty->GetPropertyValue(NewValue);
					const FText OldText = TextProperty->GetPropertyValue(OldValue);
					const auto Namespace = FTextInspector::GetNamespace(OldText);
					const auto Key = FTextInspector::GetKey(OldText);
					const auto NewNamespace = FTextInspector::GetNamespace(NewText);
					const auto NewKey = FTextInspector::GetKey(NewText);
					FString PropertyName = Property->GetName();
					if (Property->GetOwnerStruct()->GetClass()->GetFName() == TEXT("UserDefinedStruct") && Property->HasMetaData(TEXT("DisplayName")))
					{ PropertyName = Property->GetMetaData(TEXT("DisplayName")); }
					FString ExpectedKey = KeyRoot + TEXT("_") + PropertyName;
					if (Property->ArrayDim > 1) { ExpectedKey += FString::Printf(TEXT("_Index%d"), Index); }
					const bool bNativeGenerated = !NativeNamespace.IsEmpty() && NewNamespace.IsSet()
						&& TextNamespaceUtil::StripPackageNamespace(NewNamespace.GetValue()) == NativeNamespace
						&& NewKey.IsSet() && NewKey.GetValue() == ExpectedKey;
					if ((NewText.IsInitializedFromString() || NewText.IsEmpty() || bNativeGenerated) && !NewText.IsFromStringTable() && !NewText.IsCultureInvariant() && Namespace.IsSet() && Key.IsSet() && !Key.GetValue().IsEmpty())
					{ TextProperty->SetPropertyValue(NewValue, FText::ChangeKey(Namespace.GetValue(), Key.GetValue(), NewText)); }
				}
				else if (FStructProperty* StructProperty = CastField<FStructProperty>(Property))
				{
					FString NestedRoot = KeyRoot + TEXT("_") + Property->GetName();
					if (Property->ArrayDim > 1) { NestedRoot += FString::Printf(TEXT("_Index%d"), Index); }
					PreserveTextKeys(StructProperty->Struct, NewValue, OldValue, NativeNamespace, NestedRoot);
				}
			}
		}
	}

	void CopyRows(UDataTable* Target, const UDataTable* Source)
	{
		Target->EmptyTable();
		for (const auto& Row : Source->GetRowMap())
		{ Target->AddRow(Row.Key, *reinterpret_cast<const FTableRowBase*>(Row.Value)); }
	}
}

void SheetDataTableUtils::PreserveNativeImportTextKeys(UDataTable* TargetTable, const UDataTable* Snapshot)
{
	if (!TargetTable || !Snapshot || TargetTable->GetRowStruct() != Snapshot->GetRowStruct()) { return; }
	for (const auto& Row : TargetTable->GetRowMap())
	{
		if (const uint8* const* OldRow = Snapshot->GetRowMap().Find(Row.Key))
		{ PreserveTextKeys(TargetTable->GetRowStruct(), Row.Value, *OldRow, TargetTable->GetName(), Row.Key.ToString()); }
	}
}

bool SheetDataTableUtils::ApplyParsedTable(UDataTable* TargetTable, const UDataTable* Candidate, FString& OutError)
{
	OutError.Reset();
	if (!TargetTable || !Candidate || !TargetTable->GetRowStruct() || TargetTable->GetRowStruct() != Candidate->GetRowStruct())
	{ OutError = TEXT("Parsed table and destination must have the same valid RowStruct."); return false; }
	// Duplicate before modifying the live table; failures leave the disk untouched.
	UDataTable* Snapshot = DuplicateObject<UDataTable>(TargetTable, GetTransientPackage());
	const bool bWasDirty = TargetTable->GetPackage()->IsDirty();
	FDataTableEditorUtils::BroadcastPreChange(TargetTable, FDataTableEditorUtils::EDataTableChangeInfo::RowList);
	TargetTable->Modify();
	CopyRows(TargetTable, Candidate);
	for (const auto& Row : TargetTable->GetRowMap())
	{
		if (const uint8* const* OldRow = Snapshot->GetRowMap().Find(Row.Key))
		{ PreserveTextKeys(TargetTable->GetRowStruct(), Row.Value, *OldRow); }
	}
	TArray<FString> Problems;
	// Same public row callbacks and stabilizer used by UDataTable's protected OnPostDataImported.
	FString Namespace = TargetTable->GetName();
#if USE_STABLE_LOCALIZATION_KEYS
	Namespace = TextNamespaceUtil::BuildFullNamespace(Namespace, TextNamespaceUtil::EnsurePackageNamespace(TargetTable), true);
#endif
	for (const auto& Row : TargetTable->GetRowMap())
	{
		if (TargetTable->GetRowStruct()->IsChildOf(FTableRowBase::StaticStruct()))
		{ reinterpret_cast<FTableRowBase*>(Row.Value)->OnPostDataImport(TargetTable, Row.Key, Problems); }
		StabilizeLocalizationKeys::StabilizeLocalizationKeysForStruct(TargetTable->RowStruct, Row.Value, Namespace, Row.Key.ToString());
	}
	if (!Problems.IsEmpty())
	{
		CopyRows(TargetTable, Snapshot);
		TargetTable->GetPackage()->SetDirtyFlag(bWasDirty);
		OutError = FString::Join(Problems, TEXT("\n"));
	}
	FDataTableEditorUtils::BroadcastPostChange(TargetTable, FDataTableEditorUtils::EDataTableChangeInfo::RowList);
	if (Problems.IsEmpty()) { TargetTable->MarkPackageDirty(); }
	return Problems.IsEmpty();
}
