#include "World/DropPod/TerDropPod.h"

#if WITH_EDITOR
#include "Components/BoxComponent.h"
#include "GameFramework/Character.h"
#include "Misc/DataValidation.h"

EDataValidationResult ATerDropPod::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	if (Summons.IsEmpty())
	{
		Context.AddError(NSLOCTEXT("TerDropPod", "EmptySummons", "A DropPod requires at least one summon."));
		Result = EDataValidationResult::Invalid;
	}

	for (int32 Index = 0; Index < Summons.Num(); ++Index)
	{
		if (!Summons[Index].EnemyClass)
		{
			Context.AddError(FText::Format(
				NSLOCTEXT("TerDropPod", "MissingSummonClass", "Summon {0} requires an enemy class."),
				FText::AsNumber(Index)));
			Result = EDataValidationResult::Invalid;
		}
	}

	if (DoorHitWindow > 0.0f && GetClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint))
	{
		TArray<const UBoxComponent*> Boxes;
		GetActorClassDefaultComponents(GetClass(), Boxes);
		int32 TaggedBoxes = 0;
		for (const UBoxComponent* Box : Boxes)
		{
			if (Box->ComponentHasTag(DoorHitboxComponentTag))
			{
				++TaggedBoxes;
			}
		}

		if (TaggedBoxes != 1)
		{
			Context.AddError(NSLOCTEXT("TerDropPod", "InvalidDoorHitbox",
				"A DropPod with an active door hit window requires exactly one box with the DropPodDoorHitbox component tag."));
			Result = EDataValidationResult::Invalid;
		}
	}

	return CombineDataValidationResults(Result, EDataValidationResult::Valid);
}
#endif
