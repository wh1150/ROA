// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "UObject/Object.h"
#include "TerEquipmentInstance.generated.h"

class UTerEquipmentDefinition;
class UTerEquipmentManagerComponent;
class UTerItemDefinition;
class UTerItemInstance;
class UStaticMesh;

/** Runtime state for equipment committed to an equipment manager slot. */
UCLASS(BlueprintType, NotBlueprintable)
class TERGAME_API UTerEquipmentInstance : public UObject
{
	GENERATED_BODY()

public:
	static UTerEquipmentInstance* Create(
		UTerEquipmentManagerComponent* Outer,
		const UTerEquipmentDefinition* EquipmentDefinition,
		ETerEquipmentSlot EquipmentSlot,
		const UTerItemDefinition* SourceItemDefinition,
		UStaticMesh* ResolvedPresentationMesh,
		const UTerItemInstance* SourceItemInstance = nullptr);

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerEquipmentDefinition* GetEquipmentDefinition() const { return EquipmentDefinition; }

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	ETerEquipmentSlot GetEquipmentSlot() const { return EquipmentSlot; }

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerItemInstance* GetSourceItemInstance() const { return SourceItemInstance; }

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerItemDefinition* GetSourceItemDefinition() const { return SourceItemDefinition; }

	UStaticMesh* GetResolvedPresentationMesh() const { return ResolvedPresentationMesh; }

private:
	UPROPERTY()
	TObjectPtr<const UTerEquipmentDefinition> EquipmentDefinition;

	UPROPERTY()
	ETerEquipmentSlot EquipmentSlot = ETerEquipmentSlot::None;

	/** Null only for the temporary debug direct-definition equipment path. */
	UPROPERTY()
	TObjectPtr<const UTerItemInstance> SourceItemInstance;

	/** Retains the source item and its instanced fragments after the bundle handle is released. */
	UPROPERTY()
	TObjectPtr<const UTerItemDefinition> SourceItemDefinition;

	/** Retains the loaded mesh so presentation can be rebuilt after respawn. */
	UPROPERTY()
	TObjectPtr<UStaticMesh> ResolvedPresentationMesh;
};
