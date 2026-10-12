// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerItemCommonSheetParser.h"

#include "Items/TerItemRowData.h"
#include "Parser/SheetDataTableUtils.h"
#include "Parser/SheetParserUtils.h"
#include "Parser/SheetValidation.h"

#include "Engine/DataTable.h"

namespace TerItemCommonSheetParser
{
	constexpr TCHAR ParserName[] = TEXT("TerItemCommonSheetParser");
	const FString RowNameHeader = TEXT("RowName");
	const FString MaxStackCountHeader = TEXT("MaxStackCount");
	const FString PriceHeader = TEXT("Price");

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

bool UTerItemCommonSheetParser::OnParseComplete(FString& OutError)
{
	SheetValidation::FParseReport Report;
	SheetDataTableUtils::LogHeaders(TerItemCommonSheetParser::ParserName, Headers);

	FString TargetTableError;
	if (!SheetDataTableUtils::ValidateTargetTable(
		TerItemCommonSheetParser::ParserName,
		TargetTable,
		FTerItemCommonRow::StaticStruct(),
		TargetTableError))
	{
		OutError = MoveTemp(TargetTableError);
		return false;
	}

	SheetValidation::ValidateRequiredHeaders(
		Headers,
		{ TerItemCommonSheetParser::RowNameHeader, TerItemCommonSheetParser::MaxStackCountHeader, TerItemCommonSheetParser::PriceHeader },
		&Report);

	TMap<FName, FTerItemCommonRow> ParsedItemRows;
	for (int32 RowIndex = 0; RowIndex < ParsedRows.Num(); ++RowIndex)
	{
		const TMap<FString, FString>& RowData = ParsedRows[RowIndex];
		if (TerItemCommonSheetParser::IsCompletelyEmptyRow(RowData))
		{
			continue;
		}

		SheetValidation::FSheetRowReader Reader(RowData, RowIndex, Report);
		const FName RowName = Reader.GetRequiredName(TerItemCommonSheetParser::RowNameHeader);
		const int32 MaxStackCount = Reader.GetRequiredInt(TerItemCommonSheetParser::MaxStackCountHeader);
		const int32 Price = Reader.GetRequiredInt(TerItemCommonSheetParser::PriceHeader);

		if (Reader.IsValid() && MaxStackCount < 1)
		{
			Report.AddIssue(
				SheetValidation::EParseIssueSeverity::Error,
				TEXT("MaxStackCount는 1 이상이어야 합니다."),
				RowIndex,
				RowName,
				TerItemCommonSheetParser::MaxStackCountHeader,
				FString::FromInt(MaxStackCount));
		}

		if (Reader.IsValid() && Price < 0)
		{
			Report.AddIssue(
				SheetValidation::EParseIssueSeverity::Error,
				TEXT("Price는 0 이상이어야 합니다."),
				RowIndex,
				RowName,
				TerItemCommonSheetParser::PriceHeader,
				FString::FromInt(Price));
		}

		if (!RowName.IsNone() && ParsedItemRows.Contains(RowName))
		{
			Report.AddIssue(
				SheetValidation::EParseIssueSeverity::Error,
				TEXT("중복된 RowName입니다."),
				RowIndex,
				RowName,
				TerItemCommonSheetParser::RowNameHeader,
				RowName.ToString());
		}

		if (!Reader.IsValid() || RowName.IsNone() || MaxStackCount < 1 || Price < 0 || ParsedItemRows.Contains(RowName))
		{
			continue;
		}

		FTerItemCommonRow& ItemRow = ParsedItemRows.Add(RowName);
		ItemRow.MaxStackCount = MaxStackCount;
		ItemRow.Price = Price;
		Report.AddSuccess();
	}

	if (ParsedItemRows.IsEmpty())
	{
		Report.AddIssue(
			SheetValidation::EParseIssueSeverity::Error,
			TEXT("유효한 아이템 행이 없습니다."));
	}

	if (!SheetValidation::FinalizeParseReport(TerItemCommonSheetParser::ParserName, Report, OutError))
	{
		return false;
	}

	{
		SheetDataTableUtils::FScopedDataTableEditNotification EditNotification(TargetTable);
		for (const TPair<FName, FTerItemCommonRow>& Pair : ParsedItemRows)
		{
			TargetTable->AddRow(Pair.Key, Pair.Value);
		}
	}

	return true;
}
