// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Equipment/TerEquipmentInstance.h"

#include "Items/Equipment/TerEquipmentDefinition.h"
#include "Items/TerItemDefinition.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "TransformMotion/TerPresentationActor.h"
#include "TerLogChannels.h"
#include "UObject/UObjectGlobals.h"

UTerEquipmentInstance* UTerEquipmentInstance::Create(
	UTerEquipmentManagerComponent* Outer,
	const UTerEquipmentDefinition* InEquipmentDefinition,
	const ETerEquipmentSlot InEquipmentSlot,
	const UTerItemDefinition* InSourceItemDefinition,
	TSubclassOf<ATerPresentationActor> InResolvedPresentationActorClass,
	UTerItemInstance* InSourceItemInstance)
{
	if (!IsValid(Outer))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance: EquipmentManagerComponent outer is invalid."));
		return nullptr;
	}

	if (!IsValid(InEquipmentDefinition))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance: EquipmentDefinition is invalid."));
		return nullptr;
	}

	if (InEquipmentSlot == ETerEquipmentSlot::None)
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance for '%s': EquipmentSlot is None."), *GetNameSafe(InEquipmentDefinition));
		return nullptr;
	}
	if (!IsValid(InSourceItemDefinition))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance for '%s': SourceItemDefinition is invalid."), *GetNameSafe(InEquipmentDefinition));
		return nullptr;
	}
	if (!InResolvedPresentationActorClass)
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance for '%s': ResolvedPresentationActorClass is invalid."), *GetNameSafe(InEquipmentDefinition));
		return nullptr;
	}

	UTerEquipmentInstance* Instance = NewObject<UTerEquipmentInstance>(Outer);
	if (!Instance)
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance for '%s': NewObject failed."), *GetNameSafe(InEquipmentDefinition));
		return nullptr;
	}

	Instance->EquipmentDefinition = InEquipmentDefinition;
	Instance->EquipmentSlotType = InEquipmentSlot;
	Instance->SourceItemInstance = InSourceItemInstance;
	Instance->SourceItemDefinition = InSourceItemDefinition;
	Instance->ResolvedPresentationActorClass = InResolvedPresentationActorClass;
	return Instance;
}
