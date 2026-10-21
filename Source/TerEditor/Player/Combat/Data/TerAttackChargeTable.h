#pragma once

#include "GoogleSheetParserBase.h"
#include "UObject/SoftObjectPath.h"
#include "TerAttackChargeTable.generated.h"

class UDataTable;

UCLASS()
class TEREDITOR_API UTerAttackChargeTable : public UGoogleSheetParserBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge|Sheet")
	TObjectPtr<UDataTable> TargetTable;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge|Sheet")
	TObjectPtr<UDataTable> AttackTable;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge|Sheet", meta=(LongPackageName))
	FDirectoryPath DataAssetDirectory;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge|Sheet", meta=(LongPackageName))
	FDirectoryPath ChargeMotionDirectory;

protected:
	virtual bool OnParseComplete(FString& OutError) override;
};
