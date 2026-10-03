#pragma once

#include "GoogleSheetParserBase.h"
#include "UObject/SoftObjectPath.h"
#include "TerAttackMotionTable.generated.h"

class UDataTable;

UCLASS()
class TEREDITOR_API UTerAttackMotionTable : public UGoogleSheetParserBase
{
	GENERATED_BODY()

public:
	UTerAttackMotionTable();

protected:
	virtual void PostLoad() override;
	virtual bool OnParseComplete(FString& OutError) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Sheet")
	TObjectPtr<UDataTable> TargetTable;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Sheet", meta=(LongPackageName, DisplayName="Data Asset Folder Path"))
	FDirectoryPath DataAssetDirectory;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Sheet", meta=(LongPackageName, DisplayName="Montage Folder Path"))
	FDirectoryPath MontageDirectory;

private:
	// Retained to load existing parser settings into the directory fields.
	UPROPERTY()
	FString DataAssetFolderPath;

	UPROPERTY()
	FString MontageFolderPath;
};
