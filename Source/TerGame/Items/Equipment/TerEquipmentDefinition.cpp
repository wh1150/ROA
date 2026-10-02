// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Equipment/TerEquipmentDefinition.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerEquipmentDefinition)

#if WITH_EDITOR
EDataValidationResult UTerEquipmentDefinition::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);

	if (PresentationMesh.IsNull())
	{
		Context.AddError(NSLOCTEXT("TerEquipmentDefinition", "MissingPresentationMesh", "PresentationMesh must be set."));
		Result = EDataValidationResult::Invalid;
	}

	return Result;
}
#endif
