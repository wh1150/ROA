#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "TerEquipmentActorComponent.generated.h"

class UTerEquipmentManagerComponent;

/** Pawn-side spawner for the actors the player's equipment requires (EquipmentManager -> registry tag -> class). */
UCLASS(ClassGroup=(Ter))
class TERGAME_API UTerEquipmentActorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerEquipmentActorComponent();

	/** Follows that manager's required actors from now on; spawning waits for the owner's BeginPlay. */
	void InitializeWithEquipmentManager(UTerEquipmentManagerComponent* Manager);
	void Uninitialize();

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	AActor* FindEquipmentActor(UPARAM(meta=(Categories="Ter.Item.Equipment.Actor")) FGameplayTag ActorTag) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void RefreshEquipmentActors();
	void DestroyAllEquipmentActors();

	TWeakObjectPtr<UTerEquipmentManagerComponent> EquipmentManager;
	FDelegateHandle ChangedHandle;

	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<AActor>> SpawnedActors;
};
