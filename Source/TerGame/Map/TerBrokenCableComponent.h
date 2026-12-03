#pragma once

#include "CableComponent.h"
#include "TerBrokenCableComponent.generated.h"

/** Holds the cable until its support collision is available and updates the free-end effects. */
UCLASS()
class UTerBrokenCableComponent : public UCableComponent
{
	GENERATED_BODY()

public:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY()
	FVector GroundProbeEnd = FVector::ZeroVector;

	bool IsWaitingForGround() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void StartWhenGroundIsReady();

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Cable")
	bool bGroundReady = false;

	FTimerHandle GroundReadyTimer;
};
