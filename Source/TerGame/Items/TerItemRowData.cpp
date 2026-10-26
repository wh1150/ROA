// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/TerItemRowData.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemRowData)

TConstArrayView<FString> FTerEquipmentEffectRow::GetDescriptionArgumentNames()
{
	static const FString Names[] = {TEXT("Value"), TEXT("Duration"), TEXT("MaxStack"), TEXT("Event")};
	return Names;
}
