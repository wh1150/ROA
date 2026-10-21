#include "TerHumanoidMeleeEnemyStatusDataParser.h"
#include "Editor.h"
#include "ScopedTransaction.h"
#include "Parser/SheetValidation.h"
#include "Data/TerEnemyStatusTableRow.h"
#include "Combat/Data/TerCombatReactionTypes.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Parser/SheetDataTableUtils.h"
#include "UObject/UnrealType.h"
#include <type_traits>

namespace TerEnemyStatusParserPrivate
{
	// 숫자/정수/bool/Gameplay Tag를 검증한다. SheetOptional로 지정한 신규 열만 생략 가능하다.
	template<typename TRow>
	bool ParseRows(const TArray<FString>& Headers, const TArray<TMap<FString, FString>>& Rows,
		TMap<FName, TRow>& OutRows, FString& OutError)
	{
		using namespace SheetValidation;
		FParseReport Report;
		if (GEditor && GEditor->PlayWorld)
		{
			OutError = TEXT("PIE를 종료한 뒤 밸런스를 로드하세요.");
			return false;
		}
		TArray<FString> RequiredHeaders { TEXT("RowName") };
		for (TFieldIterator<FProperty> It(TRow::StaticStruct(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
		{
			if (!It->HasMetaData(TEXT("SheetOptional"))) { RequiredHeaders.Add(It->GetName()); }
		}
		ValidateRequiredHeaders(Headers, RequiredHeaders, &Report);
		if (Rows.IsEmpty())
		{
			Report.AddIssue(EParseIssueSeverity::Error, TEXT("데이터 행이 없습니다."));
		}
		if (Report.HasErrors()) { return FinalizeParseReport(TEXT("EnemyStatus"), Report, OutError); }

		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			const int32 PreviousErrors = Report.ErrorCount;
			FSheetRowReader Reader(Rows[Index], Index, Report);
			const FName Name = Reader.GetRequiredName(TEXT("RowName"));
			if (OutRows.Contains(Name))
			{
				Report.AddIssue(EParseIssueSeverity::Error, TEXT("RowName이 중복되었습니다."), Index, Name);
			}
			TRow& Row = OutRows.Add(Name);
			for (TFieldIterator<FProperty> It(TRow::StaticStruct(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				FProperty* Property = *It;
				const FString Column = Property->GetName();
				if (Property->HasMetaData(TEXT("SheetOptional")) && !Headers.Contains(Column)) { continue; }
				const FString* RawCell = Rows[Index].Find(Column);
				const bool bReactionStage = Column == TEXT("WeakReactionStage") || Column == TEXT("StrongReactionStage");
				const FString TrimmedCell = RawCell ? RawCell->TrimStartAndEnd() : FString();
				// Missing optional columns keep row defaults; empty optional cells use the same defaults.
				if (Column == TEXT("MaxPoise") && TrimmedCell.IsEmpty()) { continue; }
				const bool bNoneReactionStage = bReactionStage && TrimmedCell.Equals(TEXT("None"), ESearchCase::IgnoreCase);
				const FString Cell = bNoneReactionStage ? TerCombatGameplayTags::Reaction_None.GetTag().ToString()
					: (bReactionStage ? TrimmedCell : Reader.GetRequiredString(Column));
				void* Address = Property->ContainerPtrToValuePtr<void>(&Row);
				double Value = 0.0;
				bool bValid = false;
		
				if (FStructProperty* Struct = CastField<FStructProperty>(Property); Struct && Struct->Struct == FGameplayTag::StaticStruct())
				{
					const FName TagName(*Cell);
					const FGameplayTag Tag = TagName.IsNone() ? FGameplayTag() : FGameplayTag::RequestGameplayTag(TagName, false);
					bValid = TagName.IsNone() || (Tag.IsValid() && TerCombatReactionStages::FindDefinition(Tag) != nullptr);
					*static_cast<FGameplayTag*>(Address) = Tag;
				}
				else if (FFloatProperty* Float = CastField<FFloatProperty>(Property))
				{
					float Number = 0.0f;
					bValid = Cell.IsNumeric() && LexTryParseString(Number, *Cell) && FMath::IsFinite(Number);
					Value = Number;
					Float->SetPropertyValue(Address, Number);
				}
				else if (FIntProperty* Integer = CastField<FIntProperty>(Property))
				{
					int32 Number = 0;
					bValid = !Cell.IsEmpty();
					for (TCHAR Ch : Cell) { bValid &= FChar::IsDigit(Ch); }
					bValid &= LexTryParseString(Number, *Cell);
					Value = Number;
					Integer->SetPropertyValue(Address, Number);
				}

				if (Property->HasMetaData(TEXT("ClampMin"))) { bValid &= Value >= FCString::Atod(*Property->GetMetaData(TEXT("ClampMin"))); }
				if (Property->HasMetaData(TEXT("ClampMax"))) { bValid &= Value <= FCString::Atod(*Property->GetMetaData(TEXT("ClampMax"))); }
				if (!bValid)
				{
					Report.AddIssue(EParseIssueSeverity::Error, TEXT("값의 타입 또는 허용 범위가 잘못되었습니다."), Index, Name, Column, Cell);
				}
			}
			if (Report.ErrorCount == PreviousErrors) { Report.AddSuccess(); }
		}
		return FinalizeParseReport(TEXT("EnemyStatus"), Report, OutError);
	}
}

bool UTerHumanoidMeleeEnemyStatusDataParser::OnParseComplete(FString& OutError)
{
	using namespace SheetDataTableUtils;
	if (!ValidateTargetTable(TEXT("EnemyStatus"), TargetTable, FTerEnemyStatusTableRow::StaticStruct(), OutError))
	{
		return false;
	}
	
	TMap<FName, FTerEnemyStatusTableRow> Rows;
	if (!TerEnemyStatusParserPrivate::ParseRows(GetHeaders(), ParsedRows, Rows, OutError)) { return false; }
	// 모든 행 검증이 성공한 뒤에만 수정한다. 에디터 Undo로 되돌릴 수 있다.
	const FScopedTransaction Transaction(NSLOCTEXT("Ter", "ImportEnemyStatus", "Import Enemy Status"));
	FScopedDataTableEditNotification TableEdit(TargetTable);
	for (const auto& Entry : Rows)
	{
		TargetTable->AddRow(Entry.Key, Entry.Value);
	}
	return true;
}
