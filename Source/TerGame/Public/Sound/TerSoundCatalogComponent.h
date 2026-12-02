#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerSoundCatalogComponent.generated.h"

class UTerFootstepVFXData;
class UTerSoundCatalog;
class UTerSoundSubsystem;

/** Owns one character's catalog registration. No Tick, runtime loading or playback policy. */
UCLASS(ClassGroup=(Sound), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerSoundCatalogComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerSoundCatalogComponent();

	/** Hard references load the catalog and sounds with the owning actor's class. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	TObjectPtr<UTerSoundCatalog> Catalog;

	/** Foley-event footstep effects. Null disables them for this actor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	TObjectPtr<UTerFootstepVFXData> FootstepVFX;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<UTerSoundSubsystem> RegisteredSubsystem;
	TWeakObjectPtr<UTerSoundCatalog> RegisteredCatalog;
};
