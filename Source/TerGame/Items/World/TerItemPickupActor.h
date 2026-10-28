#pragma once

#include "Interaction/TerInteractableActor.h"
#include "Templates/SubclassOf.h"
#include "TerItemPickupActor.generated.h"

class UNiagaraComponent;
class UStaticMeshComponent;
class UTerItemDefinition;
struct FStreamableHandle;

/** Generic level-placed or runtime-spawned item pickup. */
UCLASS(Blueprintable)
class TERGAME_API ATerItemPickupActor : public ATerInteractableActor
{
	GENERATED_BODY()

public:
	ATerItemPickupActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const override;

	UFUNCTION(BlueprintPure, Category="Ter|Items|Pickup")
	const UTerItemDefinition* GetItemDefinition() const { return ItemDefinition; }

	UFUNCTION(BlueprintPure, Category="Ter|Items|Pickup")
	int32 GetQuantity() const { return Quantity; }

	UFUNCTION(BlueprintPure, Category="Ter|Items|Pickup")
	bool IsPickupAvailable() const { return bPickupAvailable; }

	/** Reversible placed-pickup state. Blueprint connects this to its progress-resolved event. */
	UFUNCTION(BlueprintCallable, Category="Ter|Items|Pickup")
	void SetPickupAvailable(bool bAvailable);

	/** Inventory action calls this only after a successful grant; prevents a second collection. */
	void NotifyCollected(ATerCharacter* Interactor);

	/** Default destroys a runtime drop. A placed-pickup BP overrides this to record progress and retain the actor. */
	UFUNCTION(BlueprintNativeEvent, Category="Ter|Items|Pickup")
	void OnCollected(ATerCharacter* Interactor);
	virtual void OnCollected_Implementation(ATerCharacter* Interactor);

	/** Spawns at the supplied transform with no lifespan and no save registration. */
	UFUNCTION(BlueprintCallable, Category="Ter|Items|Pickup", meta=(WorldContext="WorldContextObject", DeterminesOutputType="PickupActorClass", UnsafeDuringActorConstruction="true"))
	static ATerItemPickupActor* SpawnPickup(
		UObject* WorldContextObject,
		TSubclassOf<ATerItemPickupActor> PickupActorClass,
		UTerItemDefinition* InItemDefinition,
		int32 InQuantity,
		const FTransform& SpawnTransform);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Items|Pickup")
	TObjectPtr<UStaticMeshComponent> WorldMeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Items|Pickup")
	TObjectPtr<UNiagaraComponent> NiagaraComponent;

private:
	void ApplyDefinitionPresentation();
	void ApplyWorldMesh();
	void SyncDefinitionText();

	/** Pending game-world load of a WorldMesh that was not preloaded. */
	TSharedPtr<FStreamableHandle> WorldMeshLoadHandle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Items|Pickup", meta=(ExposeOnSpawn="true", AllowPrivateAccess="true"))
	TObjectPtr<UTerItemDefinition> ItemDefinition;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Items|Pickup", meta=(ClampMin="1", ExposeOnSpawn="true", AllowPrivateAccess="true"))
	int32 Quantity = 1;

	UPROPERTY(Transient)
	bool bPickupAvailable = true;
};
