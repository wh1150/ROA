#include "BossBalanceDataParser.h"

#include "Boss/Data/BossBalanceData.h"
#include "Boss/BossPatternData.h"
#include "Editor.h"
#include "ScopedTransaction.h"
#include "Parser/SheetValidation.h"
#include "Parser/SheetDataTableUtils.h"
#include "UObject/UnrealType.h"
#include <type_traits>

namespace
{
	// 두 스키마의 숫자/정수/bool 필드를 공통으로 검증한다. 열 누락은 기본값으로 대체하지 않는다.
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
			RequiredHeaders.Add(It->GetName());
		}
		ValidateRequiredHeaders(Headers, RequiredHeaders, &Report);
		if (Rows.IsEmpty())
		{
			Report.AddIssue(EParseIssueSeverity::Error, TEXT("데이터 행이 없습니다."));
		}
		if (Report.HasErrors()) { return FinalizeParseReport(TEXT("BossBalance"), Report, OutError); }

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
				const FString Cell = Reader.GetRequiredString(Column);
				void* Address = Property->ContainerPtrToValuePtr<void>(&Row);
				double Value = 0.0;
				bool bValid = false;
				if (FFloatProperty* Float = CastField<FFloatProperty>(Property))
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
				else if (FBoolProperty* Boolean = CastField<FBoolProperty>(Property))
				{
					bValid = Cell.Equals(TEXT("true"), ESearchCase::IgnoreCase) || Cell.Equals(TEXT("false"), ESearchCase::IgnoreCase)
						|| Cell == TEXT("0") || Cell == TEXT("1");
					Boolean->SetPropertyValue(Address, Cell.Equals(TEXT("true"), ESearchCase::IgnoreCase) || Cell == TEXT("1"));
				}
				if (Property->HasMetaData(TEXT("ClampMin"))) { bValid &= Value >= FCString::Atod(*Property->GetMetaData(TEXT("ClampMin"))); }
				if (Property->HasMetaData(TEXT("ClampMax"))) { bValid &= Value <= FCString::Atod(*Property->GetMetaData(TEXT("ClampMax"))); }
				if (!bValid)
				{
					Report.AddIssue(EParseIssueSeverity::Error, TEXT("값의 타입 또는 허용 범위가 잘못되었습니다."), Index, Name, Column, Cell);
				}
			}
			if constexpr (std::is_same_v<TRow, FBossPatternBalanceTableRow>)
			{
				if (Row.IdealMinDistance > Row.IdealMaxDistance || Row.HardMinDistance > Row.HardMaxDistance)
				{
					Report.AddIssue(EParseIssueSeverity::Error, TEXT("최소 거리가 최대 거리보다 큽니다."), Index, Name);
				}
			}
			if (Report.ErrorCount == PreviousErrors) { Report.AddSuccess(); }
		}
		return FinalizeParseReport(TEXT("BossBalance"), Report, OutError);
	}
}

bool UBossBalanceDataParser::OnParseComplete(FString& OutError)
{
	using namespace SheetDataTableUtils;
	if (!ValidateTargetTable(TEXT("BossBalance"), TargetTable, FBossBalanceTableRow::StaticStruct(), OutError)) { return false; }
	TMap<FName, FBossBalanceTableRow> Rows;
	if (!ParseRows(GetHeaders(), ParsedRows, Rows, OutError)) { return false; }
	// 모든 행 검증이 성공한 뒤에만 수정한다. 에디터 Undo로 되돌릴 수 있다.
	const FScopedTransaction Transaction(NSLOCTEXT("Ter", "ImportBossBalance", "Import Boss Balance"));
	FScopedDataTableEditNotification TableEdit(TargetTable);
	for (const auto& Entry : Rows)
	{
		TargetTable->AddRow(Entry.Key, Entry.Value);
	}
	return true;
}

bool UBossPatternBalanceDataParser::OnParseComplete(FString& OutError)
{
	using namespace SheetDataTableUtils;
	if (!ValidateTargetTable(TEXT("BossPatternBalance"), TargetTable, FBossPatternBalanceTableRow::StaticStruct(), OutError)) { return false; }
	TMap<FName, FBossPatternBalanceTableRow> Rows;
	if (!ParseRows(GetHeaders(), ParsedRows, Rows, OutError)) { return false; }
	TSet<FName> PatternIDs;
	for (const UBossPatternData* Pattern : TargetPatterns)
	{
		if (!IsValid(Pattern) || Pattern->GetPackage() == GetTransientPackage()
			|| Pattern->GetPackage()->HasAnyPackageFlags(PKG_CompiledIn) || Pattern->HasAnyFlags(RF_Transient | RF_ClassDefaultObject))
		{
			OutError = TEXT("TargetPatterns에 저장 가능한 패턴 DA를 지정하세요.");
			return false;
		}
		if (Pattern->PatternID.IsNone() || PatternIDs.Contains(Pattern->PatternID) || !Rows.Contains(Pattern->PatternID))
		{
			OutError = FString::Printf(TEXT("패턴 DA의 PatternID가 비어 있거나 중복되거나 시트에 없습니다: %s (%s)"),
				*Pattern->GetName(), *Pattern->PatternID.ToString());
			return false;
		}
		PatternIDs.Add(Pattern->PatternID);
	}
	// 행과 모든 대상 ID를 먼저 검증한다. 실패 시 DT/DA 어느 쪽도 수정하지 않는다.
	const FScopedTransaction Transaction(NSLOCTEXT("Ter", "ImportBossPatternBalance", "Import Boss Pattern Balance"));
	FScopedDataTableEditNotification TableEdit(TargetTable);
	for (const auto& Entry : Rows)
	{
		TargetTable->AddRow(Entry.Key, Entry.Value);
	}
	for (UBossPatternData* Asset : TargetPatterns)
	{
		const FBossPatternBalanceTableRow& Row = Rows[Asset->PatternID];
		Asset->Modify();
		Asset->BaseUtility = Row.BaseUtility;
		Asset->DistanceUtility = Row.DistanceUtility;
		Asset->IdealMinDistance = Row.IdealMinDistance;
		Asset->IdealMaxDistance = Row.IdealMaxDistance;
		Asset->DistanceFalloff = Row.DistanceFalloff;
		Asset->bUseHardRange = Row.UseHardRange;
		Asset->HardMinDistance = Row.HardMinDistance;
		Asset->HardMaxDistance = Row.HardMaxDistance;
		Asset->CooldownTime = Row.CooldownTime;
		Asset->PostEditChange();
		Asset->MarkPackageDirty();
	}
	return true;
}
