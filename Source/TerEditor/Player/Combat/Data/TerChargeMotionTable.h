#pragma once

#include "GoogleSheetParserBase.h"
#include "UObject/SoftObjectPath.h"
#include "TerChargeMotionTable.generated.h"

class UDataTable;

UCLASS()
class TEREDITOR_API UTerChargeMotionTable : public UGoogleSheetParserBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge Motion|Sheet")
	TObjectPtr<UDataTable> TargetTable;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge Motion|Sheet", meta=(LongPackageName))
	FDirectoryPath DataAssetDirectory;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Charge Motion|Sheet", meta=(LongPackageName))
	FDirectoryPath MontageDirectory;

protected:
	virtual bool OnParseComplete(FString& OutError) override;
};
