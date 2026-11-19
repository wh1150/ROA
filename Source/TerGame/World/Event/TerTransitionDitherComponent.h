#pragma once

#include "Components/ActorComponent.h"
#include "TerTransitionDitherComponent.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;

DECLARE_MULTICAST_DELEGATE_TwoParams(FTerTransitionDitherFinished, AActor*, bool /*bAppear*/);

/** One mesh slot replaced by the dither MID. The original material is held strongly (it may be a MID). */
USTRUCT()
struct FTerTransitionDitherSlot
{
	GENERATED_BODY()

	TWeakObjectPtr<UMeshComponent> Component;

	int32 Index = 0;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Material;
};

/**
 * Temporarily swaps every mesh slot of an actor (and its attached actors) to a dither dissolve material whose front
 * expands from a world origin, then restores the original materials and removes itself.
 * Used by the area transition (moving objects out/in) and by spawners released after a transition (spawn-in).
 */
UCLASS(Transient, ClassGroup=(Ter), meta=(BlueprintSpawnableComponent=false))
class TERGAME_API UTerTransitionDitherComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerTransitionDitherComponent();

	/**
	 * Starts a dither on Target, replacing a running one. FrontStartTime is in world seconds: the front radius is
	 * (Now - FrontStartTime) * Speed from Origin; pixels inside it are gone (disappear) or shown (appear).
	 */
	static UTerTransitionDitherComponent* Begin(AActor* Target, UMaterialInterface* Material, const FVector& Origin, double FrontStartTime,
		float Speed, float Band, bool bAppear);

	/** Restores the materials and removes the component without broadcasting. */
	void Cancel();

	/** Restores the materials, broadcasts OnFinished and removes the component. */
	void FinishNow();

	bool IsAppear() const { return bAppear; }

	double GetEndTime() const
	{
		return EndTime;
	}

	FTerTransitionDitherFinished OnFinished;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
	void Apply(UMaterialInterface* Material, const FVector& Origin, double FrontStartTime, float Speed, float Band, bool bInAppear);
	void Restore();

	UPROPERTY(Transient)
	TArray<FTerTransitionDitherSlot> Slots;

	TMap<TWeakObjectPtr<UMeshComponent>, bool> OriginalCastShadows;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DitherMID;

	double EndTime = 0.0;
	bool bAppear = false;
	bool bRestored = true;
};
