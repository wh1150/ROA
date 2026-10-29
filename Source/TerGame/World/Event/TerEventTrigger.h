#pragma once

#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerEventTrigger.generated.h"

class ATerEnemySpawner;
class UBoxComponent;
class UPrimitiveComponent;
class UTerEventAction;
struct FTerWorldResetMessage;

/** One-shot player-entry trigger. Blueprint children may tick for authored presentation. */
UCLASS(Blueprintable, meta=(ChildCanTick))
class TERGAME_API ATerEventTrigger : public AActor
{
	GENERATED_BODY()

public:
	ATerEventTrigger();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|World Event")
	TObjectPtr<UBoxComponent> TriggerBox;

	/** Optional completion gate, independent of the combat action's spawner. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Ter|World Event")
	TObjectPtr<ATerEnemySpawner> CompletionSpawner;

	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category="Ter|World Event")
	TArray<TObjectPtr<UTerEventAction>> Actions;

private:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);

	UPROPERTY(Transient)
	bool bTriggered = false;

	bool bExecutingActions = false;
	bool bEndingPlay = false;
	FGameplayMessageListenerHandle ResetListener;
};
