#pragma once

#include "GameFramework/GameplayMessageSubsystem.h"
#include "Interaction/TerInteractableActor.h"
#include "Items/TerItemGrade.h"
#include "Items/TerItemGrant.h"
#include "Templates/SubclassOf.h"
#include "TerItemPickupActor.generated.h"

class UNiagaraComponent;
class UStaticMeshComponent;
class UTerItemDefinition;
struct FStreamableHandle;
struct FTerWorldResetMessage;

DECLARE_MULTICAST_DELEGATE_OneParam(FTerPickupCollected, class ATerItemPickupActor*);

/** Generic level-placed or runtime-spawned item pickup. */
UCLASS(Blueprintable)
class TERGAME_API ATerItemPickupActor : public ATerInteractableActor
{
	GENERATED_BODY()

public:
	ATerItemPickupActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const override;
	virtual bool TryGetInteractionApproachPlan_Implementation(const ATerCharacter* Interactor,
		const FTerInteractionOption& Option, FTerInteractionApproachPlan& OutPlan) const override;

	UFUNCTION(BlueprintPure, Category="Ter|Items|Pickup")
	bool IsPickupAvailable() const
	{
		return bPickupAvailable && !bSpawning && !bCollecting;
	}

	FTerPickupCollected OnPickupCollected;

	UFUNCTION(BlueprintPure, Category="Ter|Items|Pickup")
	ETerItemGrade GetPickupGrade() const;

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
		const TArray<FTerItemGrant>& InItems,
		const FTransform& SpawnTransform);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Items|Pickup")
	TObjectPtr<UStaticMeshComponent> WorldMeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Items|Pickup")
	TObjectPtr<UNiagaraComponent> NiagaraComponent;

private:
	friend class UTerInteractionAction_Chest;
	friend class UTerInteractionAction_Pickup;
	friend class UTerInventoryManagerComponent;

	static ATerItemPickupActor* SpawnPickupInternal(
		UObject* WorldContextObject,
		TSubclassOf<ATerItemPickupActor> PickupActorClass,
		const TArray<FTerItemGrant>& InItems,
		int32 InNux,
		const FTransform& SpawnTransform,
		TFunction<void(ATerItemPickupActor&)> InitializePickup);

	void ApplyInventoryDropPresentation();
	void ApplyWorldMesh();
	void SyncDefinitionText();
	void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);

	FGameplayMessageListenerHandle ResetListener;

	/** Pending game-world load of a WorldMesh that was not preloaded. */
	TSharedPtr<FStreamableHandle> WorldMeshLoadHandle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Items|Pickup", meta=(ExposeOnSpawn="true", AllowPrivateAccess="true"))
	TArray<FTerItemGrant> Items;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Items|Pickup", meta=(ExposeOnSpawn="true", AllowPrivateAccess="true", ClampMin="0"))
	int32 Nux = 0;

	UPROPERTY(Transient)
	bool bPickupAvailable = true;

	bool bSpawning = false;
	bool bCollecting = false;
	bool bGrantCommitted = false;
	bool bUseInventoryDropPresentation = false;
};
