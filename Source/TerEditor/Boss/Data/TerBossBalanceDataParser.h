#pragma once

#include "GoogleSheetParserBase.h"
#include "TerBossBalanceDataParser.generated.h"

class UDataTable;
class UBossPatternData;

// 공통 수치는 DT에 저장한다. 런타임 보스는 BalanceRow로 자신의 행을 읽는다.
UCLASS(EditInlineNew)
class TEREDITOR_API UBossBalanceDataParser : public UGoogleSheetParserBase
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Output")
	TObjectPtr<UDataTable> TargetTable;
protected:
	virtual bool OnParseComplete(FString& OutError) override;
};

UCLASS(EditInlineNew)
class TEREDITOR_API UBossPatternBalanceDataParser : public UGoogleSheetParserBase
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Output")
	TObjectPtr<UDataTable> TargetTable;

	// PatternID == 시트 RowName인 DA의 수치와 계열 태그를 DT와 함께 갱신한다.
	UPROPERTY(EditAnywhere, Category="Output")
	TArray<TObjectPtr<UBossPatternData>> TargetPatterns;
protected:
	virtual bool OnParseComplete(FString& OutError) override;
};
