#pragma once

#include "GameFramework/Actor.h"
#include "World/Event/TerEventHostComponent.h"
#include "TerEventHostActor.generated.h"

class UTerEventReceiverComponent;
class UTerEventCinematicReceiverComponent;
class UTerEventTransitionReceiverComponent;
class UTerEventUIReceiverComponent;
class UTerEventObjectiveReceiverComponent;
class UTerWorldProgressComponent;

/**
 * Standalone placed event host. Settings and behavior live on the Event Host component;
 * this actor only bundles it with both receivers and a World Progress component.
 */
UCLASS(Blueprintable)
class TERGAME_API ATerEventHostActor : public AActor
{
	GENERATED_BODY()

public:
	ATerEventHostActor();

	UFUNCTION(BlueprintPure, Category="Ter|Event Host")
	UTerEventHostComponent* GetEventHost() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Event Host")
	TObjectPtr<UTerEventHostComponent> EventHost;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Event Host")
	TObjectPtr<UTerWorldProgressComponent> WorldProgress;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Event Host")
	TObjectPtr<UTerEventReceiverComponent> EventReceiver;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Event Host")
	TObjectPtr<UTerEventCinematicReceiverComponent> CinematicReceiver;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Event Host")
	TObjectPtr<UTerEventTransitionReceiverComponent> TransitionReceiver;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Event Host")
	TObjectPtr<UTerEventUIReceiverComponent> UIReceiver;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Event Host")
	TObjectPtr<UTerEventObjectiveReceiverComponent> ObjectiveReceiver;
};
