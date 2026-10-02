// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "TerEquipmentManagerComponent.generated.h"

class UTerEquipmentDefinition;
class UTerEquipmentInstance;
struct FStreamableHandle;

/** PlayerState-owned equipment state and application entry point. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerEquipmentManagerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Loads a definition's Equipped bundle and commits it only after the new equipment is ready. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Equipment")
	bool ApplyEquipmentDefinition(ETerEquipmentSlot EquipmentSlot, const UTerEquipmentDefinition* EquipmentDefinition);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Equipment")
	bool ClearEquipment(ETerEquipmentSlot EquipmentSlot);

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerEquipmentDefinition* GetEquipmentDefinition(ETerEquipmentSlot EquipmentSlot) const;

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerEquipmentInstance* GetEquipmentInstance(ETerEquipmentSlot EquipmentSlot) const;

	/** Reapplies all loaded equipment definitions to the current pawn's presentation component. */
	UFUNCTION(BlueprintCallable, Category="Ter|Equipment")
	void RefreshEquipmentPresentation();

private:
	void HandleEquipmentDefinitionLoaded(ETerEquipmentSlot EquipmentSlot, uint32 LoadRevision);
	bool CommitLoadedEquipmentDefinition(ETerEquipmentSlot EquipmentSlot, const UTerEquipmentDefinition* EquipmentDefinition);
	bool ApplyEquipmentPresentation(ETerEquipmentSlot EquipmentSlot, const UTerEquipmentDefinition* EquipmentDefinition);
	void CancelEquipmentLoad(ETerEquipmentSlot EquipmentSlot);
	void ReleaseCompletedEquipmentLoad(ETerEquipmentSlot EquipmentSlot);
	void SetEquipmentSlotTag(ETerEquipmentSlot EquipmentSlot, bool bEquipped);
	static FGameplayTag GetEquippedTagForSlot(ETerEquipmentSlot EquipmentSlot);

	class UTerPresentationComponent* GetCurrentPresentationComponent() const;

	/** PlayerState-owned equipment committed after its Equipped bundle is ready. */
	UPROPERTY(Transient)
	TMap<ETerEquipmentSlot, TObjectPtr<UTerEquipmentInstance>> EquipmentInstances;

	/** Pending replacements retain the current equipment until their bundle finishes loading successfully. */
	UPROPERTY(Transient)
	TMap<ETerEquipmentSlot, TObjectPtr<const UTerEquipmentDefinition>> PendingEquipmentDefinitions;

	TMap<ETerEquipmentSlot, uint32> EquipmentLoadRevisions;
	TMap<ETerEquipmentSlot, TSharedPtr<FStreamableHandle>> EquipmentLoadHandles;
};
