#pragma once

#include "Components/BoxComponent.h"
#include "TerObjectiveTargetComponent.generated.h"

/** An authored target identity, optionally detecting entry into its own Box. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerObjectiveTargetComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UTerObjectiveTargetComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	static void GatherTargetIds(const AActor* Target, TSet<FName>& OutTargetIds);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective Target")
	FName TargetId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective Target")
	bool bDetectReach = false;

private:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
};
