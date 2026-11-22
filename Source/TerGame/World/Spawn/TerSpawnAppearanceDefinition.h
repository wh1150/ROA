#pragma once

#include "Engine/DataAsset.h"
#include "TerSpawnAppearanceDefinition.generated.h"

class APawn;

/** Immutable appearance recipe. The spawner owns gameplay locking and the timeout. */
UCLASS(Abstract, Const)
class TERGAME_API UTerSpawnAppearanceDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	/** False means nothing started and OnFinished will not be called. */
	virtual bool StartAppearance(APawn* Enemy, FSimpleDelegate OnFinished) const PURE_VIRTUAL(UTerSpawnAppearanceDefinition::StartAppearance, return false;);

	/** Deferred appearances execute StartTimeout once when their screen wait ends. */
	virtual bool StartAppearanceWithTimeout(APawn* Enemy, FSimpleDelegate OnFinished, FSimpleDelegate StartTimeout) const;

	virtual void SkipAppearance(APawn* Enemy) const;
	virtual void OnAppearanceTimedOut(APawn* Enemy) const;

	UPROPERTY(EditAnywhere, Category="Appearance", meta=(ClampMin="0.01", Units="s"))
	float MaxDuration = 10.0f;

	UPROPERTY(EditAnywhere, Category="Appearance", meta=(ClampMin="0", Units="s"))
	float RevealDuration = 0.0f;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
