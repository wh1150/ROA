#include "World/Event/TerEventHostActor.h"

#include "Components/SceneComponent.h"
#include "World/Event/TerEventCinematicReceiverComponent.h"
#include "World/Event/TerEventTransitionReceiverComponent.h"
#include "World/Event/TerEventReceiverComponent.h"
#include "World/Event/TerEventUIReceiverComponent.h"
#include "World/Event/TerEventObjectiveReceiverComponent.h"
#include "World/Progress/TerWorldProgressComponent.h"

ATerEventHostActor::ATerEventHostActor()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	EventHost = CreateDefaultSubobject<UTerEventHostComponent>(TEXT("EventHost"));
	// Subobject names are kept from the actor-host version so placed World Progress IDs still load.
	WorldProgress = CreateDefaultSubobject<UTerWorldProgressComponent>(TEXT("WorldProgress"));
	EventReceiver = CreateDefaultSubobject<UTerEventReceiverComponent>(TEXT("EventReceiver"));
	CinematicReceiver = CreateDefaultSubobject<UTerEventCinematicReceiverComponent>(TEXT("CinematicReceiver"));
	TransitionReceiver = CreateDefaultSubobject<UTerEventTransitionReceiverComponent>(TEXT("TransitionReceiver"));
	UIReceiver = CreateDefaultSubobject<UTerEventUIReceiverComponent>(TEXT("UIReceiver"));
	ObjectiveReceiver = CreateDefaultSubobject<UTerEventObjectiveReceiverComponent>(TEXT("ObjectiveReceiver"));
}

UTerEventHostComponent* ATerEventHostActor::GetEventHost() const
{
	return EventHost;
}
