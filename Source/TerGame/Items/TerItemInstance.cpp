
#include "Items/TerItemInstance.h"

#include "Items/TerItemDefinition.h"
#include "TerLogChannels.h"
#include "UObject/UObjectGlobals.h"

UTerItemInstance* UTerItemInstance::Create(UObject* Outer, const UTerItemDefinition* Definition, const int32 StackCount)
{
	if (!IsValid(Outer))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create ItemInstance: Outer is invalid."));
		return nullptr;
	}

	if (!IsValid(Definition))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create ItemInstance: Definition is invalid."));
		return nullptr;
	}

	const int32 MaxStackCount = Definition->GetMaxStackCount();
	if (StackCount < 1 || StackCount > MaxStackCount)
	{
		UE_LOG(
			LogTer,
			Error,
			TEXT("Cannot create ItemInstance for '%s': StackCount %d is outside the valid range [1, %d]."),
			*GetNameSafe(Definition),
			StackCount,
			MaxStackCount);
		return nullptr;
	}

	UTerItemInstance* Instance = NewObject<UTerItemInstance>(Outer);
	if (!Instance)
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create ItemInstance for '%s': NewObject failed."), *GetNameSafe(Definition));
		return nullptr;
	}

	Instance->Definition = Definition;
	Instance->StackCount = StackCount;
	Instance->InstanceId = FGuid::NewGuid();
	return Instance;
}

UTerItemInstance* UTerItemInstance::CreateForRestore(
	UObject* Outer,
	const UTerItemDefinition* Definition,
	const int32 StackCount,
	const FGuid& InInstanceId)
{
	if (!InInstanceId.IsValid())
	{
		UE_LOG(LogTer, Error, TEXT("Cannot restore ItemInstance for '%s': InstanceId is invalid."), *GetNameSafe(Definition));
		return nullptr;
	}

	UTerItemInstance* Instance = Create(Outer, Definition, StackCount);
	if (!Instance)
	{
		return nullptr;
	}

	Instance->InstanceId = InInstanceId;
	return Instance;
}

bool UTerItemInstance::SetStackCount(const int32 NewStackCount)
{
	if (!Definition || NewStackCount < 1 || NewStackCount > Definition->GetMaxStackCount())
	{
		return false;
	}

	StackCount = NewStackCount;
	return true;
}
