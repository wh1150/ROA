#include "World/Spawn/TerEnemySpawner.h"

#if WITH_EDITOR
#include "AbilitySystemInterface.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "GameFramework/Pawn.h"
#include "Misc/DataValidation.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Progress/TerWorldProgressTags.h"

EDataValidationResult ATerEnemySpawner::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	UClass* Class = EnemyClass.LoadSynchronous(); // Authoring only; never used by runtime spawning.
	if (!(IsTemplate() && EnemyClass.IsNull()) &&
		(!Class || !Class->IsChildOf(APawn::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated) ||
		!Class->ImplementsInterface(UAbilitySystemInterface::StaticClass())))
	{
		Context.AddError(NSLOCTEXT("TerEnemySpawner", "InvalidEnemyClass", "EnemyClass must be a concrete Pawn class with AbilitySystemInterface."));
		Result = EDataValidationResult::Invalid;
	}
	if (Class && Class->IsChildOf(APawn::StaticClass()))
	{
		const APawn* Defaults = Class->GetDefaultObject<APawn>();
		if (Defaults && (Defaults->AutoPossessAI == EAutoPossessAI::Disabled || Defaults->AutoPossessAI == EAutoPossessAI::PlacedInWorld))
		{
			Context.AddError(NSLOCTEXT("TerEnemySpawner", "SpawnedEnemyNeedsAI", "EnemyClass must enable AutoPossessAI for spawned Pawns. Check the monster Blueprint defaults."));
			Result = EDataValidationResult::Invalid;
		}
	}
	if (SpawnTransform.ContainsNaN())
	{
		Context.AddError(NSLOCTEXT("TerEnemySpawner", "InvalidSpawnTransform", "SpawnTransform contains nonfinite values."));
		Result = EDataValidationResult::Invalid;
	}
	if (bNeverRespawnAfterDefeat)
	{
		int32 DefeatedComponents = 0;
		TInlineComponentArray<UTerWorldProgressComponent*> Components(this);
		// BP CDOs do not instantiate SCS components. Include inherited/overridden templates when validating a BP.
		if (IsTemplate())
		{
			UBlueprintGeneratedClass* ActualClass = Cast<UBlueprintGeneratedClass>(GetClass());
			for (UClass* OwnerClass = GetClass(); OwnerClass; OwnerClass = OwnerClass->GetSuperClass())
			{
				const UBlueprintGeneratedClass* BlueprintClass = Cast<UBlueprintGeneratedClass>(OwnerClass);
				const USimpleConstructionScript* SCS = BlueprintClass ? BlueprintClass->SimpleConstructionScript : nullptr;
				if (!SCS) continue;
				for (const USCS_Node* Node : SCS->GetAllNodes())
				{
					if (!Node) continue;
					if (UTerWorldProgressComponent* Component = Cast<UTerWorldProgressComponent>(Node->GetActualComponentTemplate(ActualClass)))
					{
						Components.AddUnique(Component);
					}
				}
			}
		}
		for (const UTerWorldProgressComponent* Component : Components)
		{
			if (Component->GetProgressKey().Kind == TerWorldProgressTags::Kind_Defeated) ++DefeatedComponents;
		}
		if (DefeatedComponents != 1)
		{
			Context.AddError(NSLOCTEXT("TerEnemySpawner", "MissingDefeatedProgress", "NeverRespawnAfterDefeat requires exactly one WorldProgressComponent with Kind.Defeated on this spawner."));
			Result = EDataValidationResult::Invalid;
		}
	}
	return CombineDataValidationResults(Result, EDataValidationResult::Valid);
}
#endif
