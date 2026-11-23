#pragma once

#include "World/Spawn/TerSpawnAppearanceDefinition.h"
#include "TerSpawnAppearance_SpawnAnim.generated.h"

class ULevelSequence;

UCLASS()
class TERGAME_API UTerSpawnAppearance_SpawnAnim : public UTerSpawnAppearanceDefinition
{
	GENERATED_BODY()

public:
	virtual bool StartAppearance(APawn* Enemy, FSimpleDelegate OnFinished) const override;
	virtual void SkipAppearance(APawn* Enemy) const override;
	virtual void OnAppearanceTimedOut(APawn* Enemy) const override;

	UPROPERTY(EditAnywhere, Category="Appearance")
	TObjectPtr<ULevelSequence> Sequence;

	/** Binds the actor created by the spawner. */
	UPROPERTY(EditAnywhere, Category="Appearance")
	FName SpawnedActorBindingTag = TEXT("Pod");

	UPROPERTY(EditAnywhere, Category="Appearance")
	FName SummonBindingTagPrefix = TEXT("Summon");
	
	/**
	 * Each spawned actor waits a random time in [MinRandomDelay, MaxRandomDelay] before the sequence plays.
	 * The wait counts toward MaxDuration. Skipped appearances (reset placement) do not wait.
	 */
	UPROPERTY(EditAnywhere, Category="Appearance", meta = (ClampMin = 0.0f, UIMIN = 0.0f, Units="s"))
	float MinRandomDelay = 0.0f;

	UPROPERTY(EditAnywhere, Category="Appearance", meta = (ClampMin = 0.0f, UIMIN = 0.0f, Units="s"))
	float MaxRandomDelay = 0.0f;

	/** Random start delay for one appearance, clamped to a valid non-negative range. */
	float PickStartDelay() const;
	
	UPROPERTY(EditAnywhere, Category="Appearance")
	FRotator RandomRotation;

	/** Random Rotator offset for one appearance, in degrees. */
	FRotator PickRotationOffset() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
	
};
