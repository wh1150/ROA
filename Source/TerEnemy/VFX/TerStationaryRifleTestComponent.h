#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerStationaryRifleTestComponent.generated.h"

// Opt-in firing fixture for a placed VFX test actor. Never added to Walker defaults.
UCLASS(ClassGroup=(Testing), meta=(BlueprintSpawnableComponent))
class TERENEMY_API UTerStationaryRifleTestComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UTerStationaryRifleTestComponent();
	UPROPERTY(EditAnywhere, Category="VFX Test")
	bool bEnabled = true;
	UPROPERTY(EditAnywhere, Category="VFX Test", meta=(ClampMin="0.05", Units="s"))
	float ShotInterval = 0.2f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
	void Fire();
	FTimerHandle FireTimer;
	bool bPrepared = false;
};
