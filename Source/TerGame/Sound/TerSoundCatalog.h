#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerSoundCatalog.generated.h"

class USoundBase;

/** Hard-referenced sound assets load with their catalog owner. Assets own playback policy. */
UCLASS(BlueprintType)
class TERGAME_API UTerSoundCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound", meta=(Categories="Ter.Sound", AssetBundles="Client"))
	TMap<FGameplayTag, TObjectPtr<USoundBase>> Sounds;

	/** Key: existing Foley event. Value: a Ter.Sound tag in Sounds. Animation assets keep their existing notifies. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound|Foley", meta=(Categories="Foley.Event,Ter.Sound"))
	TMap<FGameplayTag, FGameplayTag> FoleyEventTags;

	void CollectSoundPaths(TArray<FSoftObjectPath>& OutPaths) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
