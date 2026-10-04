// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/TerItemCommonSheetParser.h"

#include "Items/TerItemRowData.h"
#include "Parser/SheetDataTableUtils.h"
#include "Parser/SheetParserUtils.h"
#include "Parser/SheetValidation.h"

#include "Engine/DataTable.h"

namespace
{
	constexpr TCHAR ParserName[] = TEXT("TerItemCommonSheetParser");
	const FString RowNameHeader = TEXT("RowName");
	const FString MaxStackCountHeader = TEXT("MaxStackCount");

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
	SheetDataTableUtils::LogHeaders(ParserName, Headers);

	FString TargetTableError;
	if (!SheetDataTableUtils::ValidateTargetTable(
		ParserName,
		TargetTable,
		FTerItemCommonRow::StaticStruct(),
		TargetTableError))
	{
		Report.AddIssue(SheetValidation::EParseIssueSeverity::Error, TargetTableError);
	}

	SheetValidation::ValidateRequiredHeaders(
		Headers,
		{ RowNameHeader, MaxStackCountHeader },
		&Report);

	TMap<FName, FTerItemCommonRow> ParsedItemRows;
	for (int32 RowIndex = 0; RowIndex < ParsedRows.Num(); ++RowIndex)
	{
		const TMap<FString, FString>& RowData = ParsedRows[RowIndex];
		if (IsCompletelyEmptyRow(RowData))
		{
			continue;
		}

		SheetValidation::FSheetRowReader Reader(RowData, RowIndex, Report);
		const FName RowName = Reader.GetRequiredName(RowNameHeader);
		const int32 MaxStackCount = Reader.GetRequiredInt(MaxStackCountHeader);

		if (Reader.IsValid() && MaxStackCount < 1)
		{
			Report.AddIssue(
				SheetValidation::EParseIssueSeverity::Error,
				TEXT("MaxStackCount는 1 이상이어야 합니다."),
				RowIndex,
				RowName,
				MaxStackCountHeader,
				FString::FromInt(MaxStackCount));
		}

		if (!RowName.IsNone() && ParsedItemRows.Contains(RowName))
		{
			Report.AddIssue(
				SheetValidation::EParseIssueSeverity::Error,
				TEXT("중복된 RowName입니다."),
				RowIndex,
				RowName,
				RowNameHeader,
				RowName.ToString());
		}

		if (!Reader.IsValid() || RowName.IsNone() || MaxStackCount < 1 || ParsedItemRows.Contains(RowName))
		{
			continue;
		}

		FTerItemCommonRow& ItemRow = ParsedItemRows.Add(RowName);
		ItemRow.MaxStackCount = MaxStackCount;
		// Optional headers keep existing numeric-only sheets compatible. Missing columns preserve saved text below.
		auto ReadText = [&](const TCHAR* Column, FText& Text)
		{
			if (const FString* Cell = RowData.Find(Column)) { Text = FText::FromString(*Cell); }
			else if (TargetTable)
			{
				if (const FTerItemCommonRow* Existing = TargetTable->FindRow<FTerItemCommonRow>(RowName, TEXT("Sheet text"), false))
				{
					if (FCString::Strcmp(Column, TEXT("DisplayName")) == 0) { Text = Existing->DisplayName; }
					else if (FCString::Strcmp(Column, TEXT("Description")) == 0) { Text = Existing->Description; }
					else { Text = Existing->HelpText; }
				}
			}
		};
		ReadText(TEXT("DisplayName"), ItemRow.DisplayName);
		ReadText(TEXT("Description"), ItemRow.Description);
		ReadText(TEXT("HelpText"), ItemRow.HelpText);
		Report.AddSuccess();
	}

	if (ParsedItemRows.IsEmpty())
	{
		Report.AddIssue(
			SheetValidation::EParseIssueSeverity::Error,
			TEXT("유효한 아이템 행이 없습니다."));
	}

	if (!SheetValidation::FinalizeParseReport(ParserName, Report, OutError))
	{
		return false;
	}

	UDataTable* Candidate = NewObject<UDataTable>(GetTransientPackage());
	Candidate->RowStruct = FTerItemCommonRow::StaticStruct();
	for (const TPair<FName, FTerItemCommonRow>& Pair : ParsedItemRows) { Candidate->AddRow(Pair.Key, Pair.Value); }
	return SheetDataTableUtils::ApplyParsedTable(TargetTable, Candidate, OutError);
}
