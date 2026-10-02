#pragma once

#include "GoogleSheetParserBase.h"
#include "TerPlayerAttackTable.generated.h"

class UDataTable;

UCLASS()
class TEREDITOR_API UTerPlayerAttackTable : public UGoogleSheetParserBase
{
	GENERATED_BODY()

protected:
	virtual bool OnParseComplete(FString& OutError) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Sheet")
	TObjectPtr<UDataTable> TargetTable;
};
