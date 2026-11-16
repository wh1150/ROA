#include "World/Event/TerTrainingEventHostActor.h"

#include "World/Event/TerEventTrainingReceiverComponent.h"

ATerTrainingEventHostActor::ATerTrainingEventHostActor()
{
	TrainingReceiver = CreateDefaultSubobject<UTerEventTrainingReceiverComponent>(TEXT("TrainingReceiver"));
}
