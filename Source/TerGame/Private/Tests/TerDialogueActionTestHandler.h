#pragma once
#include "Dialogue/TerDialogueContext.h"
#include "Dialogue/TerDialogueRunner.h"
#include "TerDialogueActionTestHandler.generated.h"

/** Native fixture for legacy asynchronous action correlation tests. */
UCLASS()
class UTerDialogueActionTestHandler : public UObject, public ITerDialogueActionHandler
{
	GENERATED_BODY()
public:
	FGuid LastRequest;
	virtual ETerDialogueActionResult ExecuteDialogueAction_Implementation(UTerDialogueRunner* Runner, FName ActionId,
		const TArray<FTerDialogueMetadataValue>& Parameters, FText& OutError) override
	{
		LastRequest = Runner->GetPendingActionRequestId();
		return ETerDialogueActionResult::Pending;
	}
};
