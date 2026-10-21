#pragma once

#include "GoogleSheetParserBase.h"
#include "UObject/SoftObjectPath.h"
#include "TerAttackFollowUpTable.generated.h"

class UDataTable;

UCLASS()
class TEREDITOR_API UTerAttackFollowUpTable : public UGoogleSheetParserBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Follow Up|Sheet")
	TObjectPtr<UDataTable> TargetTable;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Follow Up|Sheet")
	TObjectPtr<UDataTable> AttackTable;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Follow Up|Sheet", meta=(LongPackageName))
	FDirectoryPath DataAssetDirectory;

protected:
	virtual bool OnParseComplete(FString& OutError) override;
};
