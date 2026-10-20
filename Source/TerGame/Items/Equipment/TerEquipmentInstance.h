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
class ATerPresentationActor;

/** Runtime state for equipment committed to an equipment manager slot. */
UCLASS(BlueprintType, NotBlueprintable)
class TERGAME_API UTerEquipmentInstance : public UObject
{
	GENERATED_BODY()

public:
	/** Checks registration and residency without loading or logging. Failed calls leave OutAssets empty. */
	static bool TryResolveLoadedEquippedAssets(
		const UTerItemDefinition* ItemDefinition,
		FString& OutError,
		TArray<TObjectPtr<UObject>>* OutAssets = nullptr);

	static UTerEquipmentInstance* Create(
		UTerEquipmentManagerComponent* Outer,
		const UTerEquipmentDefinition* EquipmentDefinition,
		ETerEquipmentSlot EquipmentSlot,
		const UTerItemDefinition* SourceItemDefinition,
		TSubclassOf<ATerPresentationActor> ResolvedPresentationActorClass,
		UTerItemInstance* SourceItemInstance = nullptr);

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerEquipmentDefinition* GetEquipmentDefinition() const { return EquipmentDefinition; }

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	ETerEquipmentSlot GetEquipmentSlot() const { return EquipmentSlotType; }

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	UTerItemInstance* GetSourceItemInstance() const { return SourceItemInstance; }

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerItemDefinition* GetSourceItemDefinition() const { return SourceItemDefinition; }

	TSubclassOf<ATerPresentationActor> GetResolvedPresentationActorClass() const { return ResolvedPresentationActorClass; }

private:
	UPROPERTY()
	TObjectPtr<const UTerEquipmentDefinition> EquipmentDefinition;

	UPROPERTY()
	ETerEquipmentSlot EquipmentSlotType = ETerEquipmentSlot::None;

	/** Null only for the temporary debug direct-definition equipment path. */
	UPROPERTY()
	TObjectPtr<UTerItemInstance> SourceItemInstance;

	/** Hard reference used after the request handle is released. */
	UPROPERTY()
	TObjectPtr<const UTerItemDefinition> SourceItemDefinition;

	/** Hard reference used to rebuild presentation independently of the completed request handle. */
	UPROPERTY()
	TSubclassOf<ATerPresentationActor> ResolvedPresentationActorClass;

	/** Keeps every resolved Equipped bundle asset resident for this equipment instance's lifetime. */
	UPROPERTY()
	TArray<TObjectPtr<UObject>> EquippedAssets;
};
