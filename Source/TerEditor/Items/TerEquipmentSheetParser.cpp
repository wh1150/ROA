// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerEquipmentSheetParser.h"

#include "Items/TerItemRowData.h"
#include "Parser/SheetDataTableUtils.h"
#include "Parser/SheetParserUtils.h"
#include "Parser/SheetValidation.h"

#include "Engine/DataTable.h"

namespace TerEquipmentSheetParser
{
	constexpr TCHAR ParserName[] = TEXT("TerEquipmentSheetParser");
	const FString RowNameHeader = TEXT("RowName");

	bool IsCompletelyEmptyRow(const TMap<FString, FString>& RowData)
	{
		for (const TPair<FString, FString>& Pair : RowData)
		{
			if (!SheetParserUtils::TrimCell(Pair.Value).IsEmpty())
			{
				return false;
			}
		}

		return true;
	}
}

bool UTerEquipmentSheetParser::OnParseComplete(FString& OutError)
{
	SheetValidation::FParseReport Report;
	SheetDataTableUtils::LogHeaders(TerEquipmentSheetParser::ParserName, Headers);

	FString TargetTableError;
	if (!SheetDataTableUtils::ValidateTargetTable(
		TerEquipmentSheetParser::ParserName,
		TargetTable,
		FTerEquipmentRow::StaticStruct(),
		TargetTableError))
	{
		OutError = MoveTemp(TargetTableError);
		return false;
	}

	SheetValidation::ValidateRequiredHeaders(Headers, {TerEquipmentSheetParser::RowNameHeader }, &Report);

	TMap<FName, FTerEquipmentRow> ParsedEquipmentRows;
	for (int32 RowIndex = 0; RowIndex < ParsedRows.Num(); ++RowIndex)
	{
		const TMap<FString, FString>& RowData = ParsedRows[RowIndex];
		if (TerEquipmentSheetParser::IsCompletelyEmptyRow(RowData))
		{
			continue;
		}

		SheetValidation::FSheetRowReader Reader(RowData, RowIndex, Report);
		const FName RowName = Reader.GetRequiredName(TerEquipmentSheetParser::RowNameHeader);

		if (!RowName.IsNone() && ParsedEquipmentRows.Contains(RowName))
		{
			Report.AddIssue(
				SheetValidation::EParseIssueSeverity::Error,
				TEXT("중복된 RowName입니다."),
				RowIndex,
				RowName,
				TerEquipmentSheetParser::RowNameHeader,
				RowName.ToString());
		}

		if (!Reader.IsValid() || RowName.IsNone() || ParsedEquipmentRows.Contains(RowName))
		{
			continue;
		}

		ParsedEquipmentRows.Add(RowName, FTerEquipmentRow());
		Report.AddSuccess();
	}

	if (ParsedEquipmentRows.IsEmpty())
	{
		Report.AddIssue(
			SheetValidation::EParseIssueSeverity::Error,
			TEXT("유효한 장비 행이 없습니다."));
	}

	if (!SheetValidation::FinalizeParseReport(TerEquipmentSheetParser::ParserName, Report, OutError))
	{
		return false;
	}

	{
		SheetDataTableUtils::FScopedDataTableEditNotification EditNotification(TargetTable);
		for (const TPair<FName, FTerEquipmentRow>& Pair : ParsedEquipmentRows)
		{
			TargetTable->AddRow(Pair.Key, Pair.Value);
		}
	}

	return true;
}
