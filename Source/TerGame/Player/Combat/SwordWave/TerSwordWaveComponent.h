#pragma once

#include "Components/ActorComponent.h"
#include "Player/Combat/SwordWave/TerSwordWaveTypes.h"
#include "TerSwordWaveComponent.generated.h"

class ATerSwordWaveActor;

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerSwordWaveComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerSwordWaveComponent();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Sword Wave|Slash")
	TSubclassOf<ATerSwordWaveActor> SlashSmall;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Sword Wave|Slash")
	TSubclassOf<ATerSwordWaveActor> SlashMedium;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Sword Wave|Slash")
	TSubclassOf<ATerSwordWaveActor> SlashLarge;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Sword Wave|Thrust")
	TSubclassOf<ATerSwordWaveActor> ThrustSmall;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Sword Wave|Thrust")
	TSubclassOf<ATerSwordWaveActor> ThrustMedium;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Sword Wave|Thrust")
	TSubclassOf<ATerSwordWaveActor> ThrustLarge;

	/** Spawns a wave using the owning character's visible facing. */
	UFUNCTION(BlueprintCallable, Category="Combat|Sword Wave")
	ATerSwordWaveActor* FireSwordWave(bool bThrust, ETerSwordWaveStrength Strength,
		const FRotator& RotationOffset, const FVector& SpawnOffset);
};
