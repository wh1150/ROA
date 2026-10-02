#include "TerPlayerAttackTable.h"

#include "DataTableEditorUtils.h"
#include "Engine/DataTable.h"
#include "String/LexFromString.h"
#include "Parser/SheetParserUtils.h"
#include "Player/Combat/Data/TerPlayerAttackData.h"

bool UTerPlayerAttackTable::OnParseComplete(FString& OutError)
{
	if (!IsValid(TargetTable))
	{
		OutError = TEXT("Target Table is not assigned.");
		return false;
	}
	if (TargetTable->GetRowStruct() != FTerPlayerAttackTableRow::StaticStruct())
	{
		OutError = TEXT("Target Table must use FTerPlayerAttackTableRow.");
		return false;
	}

	const TArray<FString> RequiredHeaders = {
		TEXT("RowName"), TEXT("ComboIndex"), TEXT("Type"), TEXT("Damage"), TEXT("Animation")
	};
	const TArray<FString> SheetHeaders = GetHeaders();
	for (const FString& Header : RequiredHeaders)
	{
		if (!SheetHeaders.Contains(Header))
		{
			OutError = FString::Printf(TEXT("Missing required header: %s"), *Header);
			return false;
		}
	}

	TMap<FName, FTerPlayerAttackTableRow> NewRows;
	for (int32 RowIndex = 0; RowIndex < GetRowCount(); ++RowIndex)
	{
		TMap<FString, FString> RowData;
		if (!GetRowAt(RowIndex, RowData))
		{
			OutError = FString::Printf(TEXT("Could not read row %d."), RowIndex + 1);
			return false;
		}
		const FString RowNameString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("RowName")));
		if (SheetParserUtils::IsUnsetValue(RowNameString))
		{
			continue;
		}
		const FName RowName(*RowNameString);
		if (NewRows.Contains(RowName))
		{
			OutError = FString::Printf(TEXT("Duplicate RowName: %s"), *RowNameString);
			return false;
		}

		FTerPlayerAttackTableRow NewRow;
		NewRow.ComboIndex = SheetParserUtils::ParseNameValue(RowData.FindRef(TEXT("ComboIndex")));
		NewRow.Type = SheetParserUtils::ParseNameValue(RowData.FindRef(TEXT("Type")));
		NewRow.Animation = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("Animation")));
		const FString DamageString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("Damage")));
		if (!LexTryParseString(NewRow.Damage, *DamageString) || !FMath::IsFinite(NewRow.Damage))
		{
			OutError = FString::Printf(TEXT("Invalid Damage in row %s: %s"), *RowNameString, *DamageString);
			return false;
		}
		NewRows.Add(RowName, MoveTemp(NewRow));
	}

	FDataTableEditorUtils::BroadcastPreChange(TargetTable, FDataTableEditorUtils::EDataTableChangeInfo::RowList);
	TargetTable->Modify();
	TargetTable->EmptyTable();
	for (const TPair<FName, FTerPlayerAttackTableRow>& Row : NewRows)
	{
		TargetTable->AddRow(Row.Key, Row.Value);
	}
	TargetTable->HandleDataTableChanged();
	TargetTable->MarkPackageDirty();
	FDataTableEditorUtils::BroadcastPostChange(TargetTable, FDataTableEditorUtils::EDataTableChangeInfo::RowList);
	OutError.Reset();
	return true;
}
