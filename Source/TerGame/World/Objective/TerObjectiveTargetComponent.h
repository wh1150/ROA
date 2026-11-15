#pragma once

#include "Components/BoxComponent.h"
#include "TerObjectiveTargetComponent.generated.h"

class APawn;
class ATerEnemySpawner;

/** Attach to a level actor, enemy or spawner. The box is used only when reach detection is enabled. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerObjectiveTargetComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UTerObjectiveTargetComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Objective Target")
	FName TargetId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Objective Target")
	bool bDetectReach = false;

	static TArray<FName> GetTargetIds(const AActor* Actor);
	static void NotifyInteractionCompleted(APawn* PlayerPawn, const TArray<FName>& TargetIds);

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* Component, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 BodyIndex, bool bFromSweep, const FHitResult& Hit);

	UFUNCTION()
	void HandleSpawnedEnemyDefeated(APawn* Enemy);

	TWeakObjectPtr<ATerEnemySpawner> Spawner;
};
