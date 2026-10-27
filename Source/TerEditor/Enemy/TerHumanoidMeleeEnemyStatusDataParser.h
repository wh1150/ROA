#pragma once

#include "CoreMinimal.h"
#include "GoogleSheetParserBase.h"
#include "TerHumanoidMeleeEnemyStatusDataParser.generated.h"

UCLASS()
class TEREDITOR_API UTerHumanoidMeleeEnemyStatusDataParser : public UGoogleSheetParserBase {
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere)
	TObjectPtr<UDataTable> TargetTable;
	
protected:
	virtual bool OnParseComplete(FString& OutError) override;
};
