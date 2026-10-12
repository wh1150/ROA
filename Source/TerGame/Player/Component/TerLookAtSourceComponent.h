#pragma once

#include "Components/SphereComponent.h"
#include "TerLookAtSourceComponent.generated.h"

/** Sphere that registers its owner as a look-at candidate for overlapping players. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerLookAtSourceComponent : public USphereComponent
{
	GENERATED_BODY()

public:
	UTerLookAtSourceComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|LookAt")
	int32 Priority = 0;

	/** Look-at point in this component's local space, independent of the sphere radius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|LookAt", meta=(MakeEditWidget="true"))
	FVector TargetOffset = FVector::ZeroVector;

	UFUNCTION(BlueprintPure, Category="Ter|LookAt")
	FVector GetLookAtLocation() const { return GetComponentTransform().TransformPosition(TargetOffset); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);
};
