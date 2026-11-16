#pragma once

#include "World/Event/TerEventHostActor.h"
#include "TerTrainingEventHostActor.generated.h"

class UTerEventTrainingReceiverComponent;

/** Event host bundle for tutorial Scripts: the standard receivers plus the TrainingDemo receiver (D120). */
UCLASS(Blueprintable)
class TERGAME_API ATerTrainingEventHostActor : public ATerEventHostActor
{
	GENERATED_BODY()

public:
	ATerTrainingEventHostActor();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Event Host")
	TObjectPtr<UTerEventTrainingReceiverComponent> TrainingReceiver;
};
