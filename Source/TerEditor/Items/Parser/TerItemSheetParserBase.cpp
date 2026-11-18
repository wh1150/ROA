// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerItemSheetParserBase.h"

#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "Internationalization/Text.h"
#include "Items/TerItemRowData.h"
#include "Parser/SheetDataTableUtils.h"
#include "Parser/SheetValidation.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace TerItemSheetParserBasePrivate
{
	bool FinalizeConfigurationReport(const TCHAR* ParserName, const SheetValidation::FParseReport& Report, FString& OutError)
	{
		const bool bSuccess = SheetValidation::FinalizeParseReport(ParserName, Report, OutError);
		if (!bSuccess)
		{
			for (const auto& Issue : Report.Issues)
			{
				if (Issue.Severity == SheetValidation::EParseIssueSeverity::Error)
				{
					OutError += TEXT(" ") + Issue.Message;
					break;
				}
			}
		}
		return bSuccess;
	}

	bool IsEmptyRow(const TMap<FString, FString>& RowData)
	{
		for (const auto& Cell : RowData)
		{
			if (!Cell.Value.TrimStartAndEnd().IsEmpty()) { return false; }
		}
		return true;
	}

	bool ParseInt32(const FString& Cell, int32& OutValue)
	{
		int32 Index = Cell.StartsWith(TEXT("-")) || Cell.StartsWith(TEXT("+")) ? 1 : 0;
		if (Index == Cell.Len()) { return false; }
		const bool bNegative = Cell.StartsWith(TEXT("-"));
		const int64 Limit = bNegative ? -static_cast<int64>(MIN_int32) : MAX_int32;
		int64 Value = 0;
		for (; Index < Cell.Len(); ++Index)
		{
			const TCHAR Digit = Cell[Index];
			if (Digit < TEXT('0') || Digit > TEXT('9')) { return false; }
			Value = Value * 10 + (Digit - TEXT('0'));
			if (Value > Limit) { return false; }
		}
		OutValue = static_cast<int32>(bNegative ? -Value : Value);
		return true;
	}

	bool ParseFloat(const FString& Cell, float& OutValue)
	{
		int32 Index = Cell.StartsWith(TEXT("-")) || Cell.StartsWith(TEXT("+")) ? 1 : 0;
		auto ReadDigits = [&]()
		{
			const int32 Start = Index;
			while (Index < Cell.Len() && Cell[Index] >= TEXT('0') && Cell[Index] <= TEXT('9')) { ++Index; }
			return Index > Start;
		};
		bool bHasDigits = ReadDigits();
		if (Index < Cell.Len() && Cell[Index] == TEXT('.'))
		{
			++Index;
			bHasDigits = ReadDigits() || bHasDigits;
		}
		if (!bHasDigits) { return false; }
		if (Index < Cell.Len() && (Cell[Index] == TEXT('e') || Cell[Index] == TEXT('E')))
		{
			++Index;
			if (Index < Cell.Len() && (Cell[Index] == TEXT('-') || Cell[Index] == TEXT('+'))) { ++Index; }
			if (!ReadDigits()) { return false; }
		}
		return Index == Cell.Len() && LexTryParseString(OutValue, *Cell) && FMath::IsFinite(OutValue);
	}

	bool ParseCell(FProperty* Property, void* Address, const FString& RawCell, FString& OutError)
	{
		if (Property->ArrayDim != 1)
		{
			OutError = TEXT("고정 배열 열은 지원하지 않습니다.");
			return false;
		}
		if (FStrProperty* String = CastField<FStrProperty>(Property))
		{
			String->SetPropertyValue(Address, RawCell);
			return true;
		}
		const FString Cell = RawCell.TrimStartAndEnd();
		if (FTextProperty* Text = CastField<FTextProperty>(Property))
		{
			if (Cell.StartsWith(TEXT("NSLOCTEXT("), ESearchCase::CaseSensitive)
				|| Cell.StartsWith(TEXT("LOCTEXT("), ESearchCase::CaseSensitive))
			{
				OutError = TEXT("시트에서 NSLOCTEXT/LOCTEXT로 번역 키를 지정할 수 없습니다. 일반 텍스트를 입력하세요.");
				return false;
			}
			FText Value;
			const bool bStringTable = Cell.StartsWith(TEXT("LOCTABLE("), ESearchCase::CaseSensitive);
			const bool bInvariant = Cell.StartsWith(TEXT("INVTEXT("), ESearchCase::CaseSensitive);
			if (bStringTable || bInvariant)
			{
				const TCHAR* End = FTextStringHelper::ReadFromBuffer(*Cell, Value);
				// ReadFromBuffer falls back to FromString on malformed macros, consuming the whole input.
				if (!End || !FString(End).TrimStartAndEnd().IsEmpty() || Value.IsInitializedFromString()
					|| (bStringTable ? !Value.IsFromStringTable() : !Value.IsCultureInvariant()))
				{
					OutError = TEXT("LOCTABLE/INVTEXT 형식이 잘못되었습니다.");
					return false;
				}
			}
			else { Value = FText::FromString(RawCell); }
			Text->SetPropertyValue(Address, Value);
			return true;
		}
		if (Cell.IsEmpty())
		{
			OutError = TEXT("빈 셀은 사용할 수 없습니다. 숫자, bool, 이름, 태그 또는 enum 값을 명시하세요.");
			return false;
		}

		bool bValid = false;
		bool bNumeric = false;
		double NumericValue = 0.0;
		FEnumProperty* EnumProperty = CastField<FEnumProperty>(Property);
		FByteProperty* ByteProperty = CastField<FByteProperty>(Property);
		if (EnumProperty || (ByteProperty && ByteProperty->Enum))
		{
			const UEnum* Enum = EnumProperty ? EnumProperty->GetEnum() : ByteProperty->Enum.Get();
			const int32 Index = Enum->GetIndexByNameString(Cell, EGetByNameFlags::CaseSensitive);
			bValid = Index != INDEX_NONE && !Enum->HasMetaData(TEXT("Hidden"), Index)
				&& !Enum->GetNameStringByIndex(Index).EndsWith(TEXT("_MAX"));
			if (bValid)
			{
				const int64 Value = Enum->GetValueByIndex(Index);
				if (EnumProperty) { EnumProperty->GetUnderlyingProperty()->SetIntPropertyValue(Address, Value); }
				else { ByteProperty->SetPropertyValue(Address, static_cast<uint8>(Value)); }
				NumericValue = static_cast<double>(Value);
				bNumeric = true;
			}
		}
		else if (FFloatProperty* Float = CastField<FFloatProperty>(Property))
		{
			float Value = 0.0f;
			bValid = ParseFloat(Cell, Value);
			Float->SetPropertyValue(Address, Value);
			NumericValue = Value;
			bNumeric = true;
		}
		else if (FIntProperty* Integer = CastField<FIntProperty>(Property))
		{
			int32 Value = 0;
			bValid = ParseInt32(Cell, Value);
			Integer->SetPropertyValue(Address, Value);
			NumericValue = Value;
			bNumeric = true;
		}
		else if (FBoolProperty* Boolean = CastField<FBoolProperty>(Property))
		{
			const bool bTrue = Cell.Equals(TEXT("true"), ESearchCase::IgnoreCase) || Cell == TEXT("1");
			bValid = bTrue || Cell.Equals(TEXT("false"), ESearchCase::IgnoreCase) || Cell == TEXT("0");
			Boolean->SetPropertyValue(Address, bTrue);
		}
		else if (FNameProperty* Name = CastField<FNameProperty>(Property))
		{
			bValid = Cell.Len() < NAME_SIZE && !Cell.Equals(TEXT("None"), ESearchCase::IgnoreCase);
			if (bValid) { Name->SetPropertyValue(Address, FName(*Cell)); }
		}
		else if (FStructProperty* Struct = CastField<FStructProperty>(Property);
			Struct && Struct->Struct == FGameplayTag::StaticStruct())
		{
			FGameplayTag Tag;
			FString TagName = Cell;
			if (Property->GetOwnerStruct() == FTerEquipmentRow::StaticStruct()
				&& Property->GetFName() == GET_MEMBER_NAME_CHECKED(FTerEquipmentRow, SlotType)
				&& !Cell.StartsWith(TEXT("Ter."), ESearchCase::CaseSensitive))
			{
				TagName = TEXT("Ter.Item.Equipment.Slot.") + Cell;
			}
			if (TagName.Len() < NAME_SIZE)
			{
				Tag = FGameplayTag::RequestGameplayTag(FName(*TagName), false);
			}
			if (!Tag.IsValid() && Property->GetOwnerStruct() == FTerEquipmentEffectRow::StaticStruct()
				&& Property->GetFName() == GET_MEMBER_NAME_CHECKED(FTerEquipmentEffectRow, EffectTag))
			{
				const FString ExpandedTag = TEXT("Ter.Item.Effect.Equipment.") + Cell;
				if (ExpandedTag.Len() < NAME_SIZE)
				{
					Tag = FGameplayTag::RequestGameplayTag(FName(*ExpandedTag), false);
				}
			}
			else if (!Tag.IsValid() && Property->GetOwnerStruct() == FTerConsumableEffectRow::StaticStruct()
				&& Property->GetFName() == GET_MEMBER_NAME_CHECKED(FTerConsumableEffectRow, EffectTag))
			{
				const FString ExpandedTag = TEXT("Ter.Item.Effect.Consumable.") + Cell;
				if (ExpandedTag.Len() < NAME_SIZE)
				{
					Tag = FGameplayTag::RequestGameplayTag(FName(*ExpandedTag), false);
				}
			}
			bValid = Tag.IsValid();
			*static_cast<FGameplayTag*>(Address) = Tag;
			if (!bValid)
			{
				OutError = TEXT("등록되지 않은 GameplayTag입니다.");
				return false;
			}
		}
		else
		{
			OutError = FString::Printf(TEXT("지원하지 않는 프로퍼티 형식입니다: %s"), *Property->GetCPPType());
			return false;
		}
		if (!bValid)
		{
			OutError = FString::Printf(TEXT("%s 형식의 값이 아닙니다."), *Property->GetCPPType());
			return false;
		}
		for (const TCHAR* Bound : {TEXT("ClampMin"), TEXT("ClampMax")})
		{
			if (!bNumeric || !Property->HasMetaData(Bound)) { continue; }
			const FString LimitText = Property->GetMetaData(Bound);
			const double Limit = FCString::Atod(*LimitText);
			if ((FCString::Strcmp(Bound, TEXT("ClampMin")) == 0 && NumericValue < Limit)
				|| (FCString::Strcmp(Bound, TEXT("ClampMax")) == 0 && NumericValue > Limit))
			{
				OutError = FString::Printf(TEXT("허용 범위를 벗어났습니다: %s=%s"), Bound, *LimitText);
				return false;
			}
		}
		return true;
	}
}

bool UTerItemSheetParserBase::OnParseComplete(FString& OutError)
{
	using namespace SheetValidation;
	using namespace TerItemSheetParserBasePrivate;
	FParseReport Report;
	const FString ParserName = GetClass()->GetName();
	UScriptStruct* RowStruct = GetExpectedRowStruct();
	SheetDataTableUtils::LogHeaders(*ParserName, Headers);
	FString TableError;
	if (!SheetDataTableUtils::ValidateTargetTable(*ParserName, TargetTable, RowStruct, TableError))
	{
		Report.AddIssue(EParseIssueSeverity::Error, TableError, INDEX_NONE, NAME_None, TEXT("TargetTable"));
		return FinalizeConfigurationReport(*ParserName, Report, OutError);
	}
	TArray<FString> RequiredHeaders {TEXT("RowName")};
	TArray<FString> KnownHeaders {TEXT("RowName")};
	for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
	{
		KnownHeaders.Add(It->GetName());
		if (!It->HasMetaData(TEXT("SheetOptional"))) { RequiredHeaders.Add(It->GetName()); }
	}
	for (const FString& Header : Headers)
	{
		if (!KnownHeaders.Contains(Header))
		{
			Report.AddIssue(EParseIssueSeverity::Warning, TEXT("RowStruct에 없는 헤더입니다. 이 열은 읽지 않습니다."),
				INDEX_NONE, NAME_None, Header);
		}
	}
	ValidateRequiredHeaders(Headers, RequiredHeaders, &Report);
	if (Report.HasErrors()) { return FinalizeConfigurationReport(*ParserName, Report, OutError); }

	TStrongObjectPtr<UDataTable> Candidate(NewObject<UDataTable>(GetTransientPackage(), NAME_None, RF_Transient));
	Candidate->RowStruct = RowStruct;
	TSet<FName> SeenNames;
	for (int32 RowIndex = 0; RowIndex < ParsedRows.Num(); ++RowIndex)
	{
		const auto& RowData = ParsedRows[RowIndex];
		if (IsEmptyRow(RowData)) { continue; }
		const int32 PreviousErrors = Report.ErrorCount;
		FSheetRowReader Reader(RowData, RowIndex, Report);
		if (RowData.FindRef(TEXT("RowName")).TrimStartAndEnd().Len() >= NAME_SIZE)
		{
			Report.AddIssue(EParseIssueSeverity::Error, TEXT("RowName이 너무 깁니다."), RowIndex, NAME_None, TEXT("RowName"));
			continue;
		}
		const FName RowName = Reader.GetRequiredName(TEXT("RowName"));
		if (!RowName.IsNone())
		{
			if (SeenNames.Contains(RowName))
			{
				Report.AddIssue(EParseIssueSeverity::Error, TEXT("중복된 RowName입니다."), RowIndex, RowName, TEXT("RowName"), RowName.ToString());
			}
			SeenNames.Add(RowName);
		}
		FStructOnScope Row(RowStruct);
		// Only omitted optional columns retain old values; present cells always overwrite them.
		if (const uint8* const* OldRow = TargetTable->GetRowMap().Find(RowName))
		{
			RowStruct->CopyScriptStruct(Row.GetStructMemory(), *OldRow);
		}
		for (TFieldIterator<FProperty> It(RowStruct); It; ++It)
		{
			FProperty* Property = *It;
			const FString Column = Property->GetName();
			if (!Headers.Contains(Column)) { continue; }
			const FString Cell = RowData.FindRef(Column);
			FString CellError;
			if (!ParseCell(Property, Property->ContainerPtrToValuePtr<void>(Row.GetStructMemory()), Cell, CellError))
			{
				Report.AddIssue(EParseIssueSeverity::Error, CellError, RowIndex, RowName, Column, Cell);
			}
		}
		if (Report.ErrorCount != PreviousErrors || !Reader.IsValid()) { continue; }
		ValidateRow(Row.GetStructMemory(), Reader);
		Candidate->AddRow(RowName, Row.GetStructMemory(), RowStruct);
		Report.AddSuccess();
	}
	if (Candidate->GetRowMap().IsEmpty())
	{
		Report.AddIssue(EParseIssueSeverity::Error, TEXT("유효한 데이터 행이 없습니다. 시트 탭과 범위를 확인하세요."),
			INDEX_NONE, NAME_None, TEXT("RowName"));
	}
	if (!Report.HasErrors())
	{
		TArray<FString> DeletedNames;
		for (const auto& ExistingRow : TargetTable->GetRowMap())
		{
			if (!Candidate->GetRowMap().Contains(ExistingRow.Key)) { DeletedNames.Add(ExistingRow.Key.ToString()); }
		}
		if (!DeletedNames.IsEmpty())
		{
			DeletedNames.Sort();
			const int32 DeletedCount = DeletedNames.Num();
			constexpr int32 MaxPreviewNames = 10;
			if (DeletedCount > MaxPreviewNames) { DeletedNames.SetNum(MaxPreviewNames); }
			Report.AddIssue(EParseIssueSeverity::Warning,
				FString::Printf(TEXT("시트에 없어 삭제될 기존 row %d개: %s%s. 시트 탭과 범위를 확인하세요."),
					DeletedCount, *FString::Join(DeletedNames, TEXT(", ")), DeletedCount > MaxPreviewNames ? TEXT(" ... (앞 10개)") : TEXT("")),
				INDEX_NONE, NAME_None, TEXT("RowName"));
		}
	}
	if (!FinalizeParseReport(*ParserName, Report, OutError)) { return false; }
	return SheetDataTableUtils::ApplyParsedTable(TargetTable, Candidate.Get(), OutError);
}

void UTerItemSheetParserBase::WarnMissingCommonRow(const UDataTable* CommonTable, FName ItemRowName,
	SheetValidation::FSheetRowReader& Reader) const
{
	if (!CommonTable || CommonTable->GetRowStruct() != FTerItemCommonRow::StaticStruct())
	{
		Reader.AddWarning(TEXT("CommonTable이 없거나 Common row 형식이 아니어서 ItemRowName 존재 검사를 생략합니다."),
			TEXT("ItemRowName"), ItemRowName.ToString());
	}
	else if (!CommonTable->GetRowMap().Contains(ItemRowName))
	{
		Reader.AddWarning(FString::Printf(TEXT("CommonTable %s에 ItemRowName이 없습니다."), *CommonTable->GetPathName()),
			TEXT("ItemRowName"), ItemRowName.ToString());
	}
}

void UTerItemSheetParserBase::WarnUnknownDescriptionArguments(const FText& Description,
	TConstArrayView<FString> AllowedNames, SheetValidation::FSheetRowReader& Reader) const
{
	TArray<FString> Names;
	FTextFormat(Description).GetFormatArgumentNames(Names);
	for (const FString& Name : Names)
	{
		if (!AllowedNames.ContainsByPredicate([&Name](const FString& AllowedName)
			{ return AllowedName.Equals(Name, ESearchCase::CaseSensitive); }))
		{
			Reader.AddWarning(FString::Printf(TEXT("알 수 없는 Description 인자 {%s}입니다."), *Name), TEXT("Description"), Description.BuildSourceString());
		}
	}
}
