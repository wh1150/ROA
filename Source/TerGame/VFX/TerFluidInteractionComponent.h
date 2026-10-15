#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerFluidInteractionComponent.generated.h"

class UTerFluidInteractionProfile;
class UTerFluidInteractionReceiverComponent;

/** Attack-side endpoint: animation, weapon hits and explosions all call the same function. */
UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerFluidInteractionComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FluidNinja") TObjectPtr<UTerFluidInteractionProfile> DefaultProfile;
	/** Optional explicit override for legacy tests. Leave empty to discover runtime receivers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FluidNinja") TObjectPtr<AActor> ReceiverActor;
	UFUNCTION(BlueprintCallable, Category="FluidNinja") bool TriggerInteraction(FTransform WorldTransform, UTerFluidInteractionProfile* Profile = nullptr);
};
