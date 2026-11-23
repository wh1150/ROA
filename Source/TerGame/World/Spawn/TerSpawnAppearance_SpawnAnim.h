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

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
