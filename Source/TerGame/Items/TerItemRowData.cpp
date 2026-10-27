// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/TerItemRowData.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemRowData)

TConstArrayView<FString> FTerEquipmentEffectRow::GetDescriptionArgumentNames()
{
	static const FString Names[] = {TEXT("Value"), TEXT("Duration"), TEXT("MaxStack"), TEXT("Event")};
	static_assert(UE_ARRAY_COUNT(Names) == 4, "Update TerEquipmentEffectSourcePrivate argument indices when changing this list.");
	return Names;
}
