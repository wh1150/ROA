#pragma once

#include "Chaos/ChaosEngineInterface.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerFootstepVFXData.generated.h"

class UNiagaraSystem;

/** One group of Foley events sharing surface effects. A present key with a None value means "no effect". */
USTRUCT(BlueprintType)
struct TERGAME_API FTerFootstepVFXRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX", meta=(Categories="Foley.Event"))
	FGameplayTagContainer Events;

	/** SurfaceType_Default is this group's fallback when the hit surface has no key. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX")
	TMap<TEnumAsByte<EPhysicalSurface>, TObjectPtr<UNiagaraSystem>> Surfaces;
};

/** Foley event + physical surface -> Niagara. Hard references load with the owning catalog component. */
UCLASS(BlueprintType)
class TERGAME_API UTerFootstepVFXData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Used for events not listed in Rules. Its Events container is ignored. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX")
	FTerFootstepVFXRule Default;

	/** First rule containing the event wins. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="VFX")
	TArray<FTerFootstepVFXRule> Rules;

	/** Returns null when nothing is configured or the matched entry is explicitly None. */
	UNiagaraSystem* FindEffect(FGameplayTag FoleyEvent, EPhysicalSurface Surface) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
