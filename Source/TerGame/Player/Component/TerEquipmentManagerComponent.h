// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "TerEquipmentManagerComponent.generated.h"

class UTerEquipmentDefinition;
struct FStreamableHandle;

/** PlayerState-owned equipment state and application entry point. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerEquipmentManagerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Stores a slot definition and loads its Equipped bundle before applying it to the current pawn. */
	UFUNCTION(BlueprintCallable, Category="Ter|Equipment")
	bool ApplyEquipmentDefinition(ETerEquipmentSlot EquipmentSlot, const UTerEquipmentDefinition* EquipmentDefinition);

	UFUNCTION(BlueprintCallable, Category="Ter|Equipment")
	bool ClearEquipment(ETerEquipmentSlot EquipmentSlot);

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerEquipmentDefinition* GetEquipmentDefinition(ETerEquipmentSlot EquipmentSlot) const;

	/** Reapplies all loaded equipment definitions to the current pawn's presentation component. */
	UFUNCTION(BlueprintCallable, Category="Ter|Equipment")
	void RefreshEquipmentPresentation();

private:
	void HandleEquipmentDefinitionLoaded(ETerEquipmentSlot EquipmentSlot, uint32 LoadRevision);
	bool ApplyLoadedEquipmentDefinition(ETerEquipmentSlot EquipmentSlot, const UTerEquipmentDefinition* EquipmentDefinition);
	void CancelEquipmentLoad(ETerEquipmentSlot EquipmentSlot);

	class UTerPresentationComponent* GetCurrentPresentationComponent() const;

	/** PlayerState-owned persistent equipment selection. */
	UPROPERTY(Transient)
	TMap<ETerEquipmentSlot, TObjectPtr<const UTerEquipmentDefinition>> EquipmentDefinitions;

	TMap<ETerEquipmentSlot, uint32> EquipmentLoadRevisions;
	TMap<ETerEquipmentSlot, TSharedPtr<FStreamableHandle>> EquipmentLoadHandles;
};
