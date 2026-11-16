#pragma once

#include "Components/ActorComponent.h"
#include "World/Event/TerTransitionDitherComponent.h"
#include "TerMaterialDissolveComponent.generated.h"

/** Temporary replacement material; intentionally mirrors the dither's slot ownership rules. */
UCLASS(Transient)
class TERGAME_API UTerMaterialDissolveComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerMaterialDissolveComponent();
	static UTerMaterialDissolveComponent* Begin(AActor* Target, UMaterialInterface* Material,
		float Duration, FSimpleDelegate OnFinished);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
	void Restore();

	UPROPERTY(Transient)
	TArray<FTerTransitionDitherSlot> Slots;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DissolveMID;

	FSimpleDelegate Finished;
	double StartTime = 0.0;
	float DurationSeconds = 1.0f;
};
