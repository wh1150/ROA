#include "World/Spawn/TerEnemySpawner.h"

#if WITH_EDITOR
#include "AbilitySystemInterface.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "GameFramework/Pawn.h"
#include "LevelSequence.h"
#include "Misc/DataValidation.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Progress/TerWorldProgressTags.h"
#include "World/DropPod/TerDropPod.h"
#include "World/Spawn/TerSpawnAppearance_SpawnAnim.h"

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
	if (Class && Class->IsChildOf(APawn::StaticClass()) &&
		!Class->ImplementsInterface(UTerSummoningPawn::StaticClass()))
	{
		const APawn* Defaults = Class->GetDefaultObject<APawn>();
		if (Defaults && (Defaults->AutoPossessAI == EAutoPossessAI::Disabled || Defaults->AutoPossessAI == EAutoPossessAI::PlacedInWorld))
		{
			Context.AddError(NSLOCTEXT("TerEnemySpawner", "SpawnedEnemyNeedsAI", "EnemyClass must enable AutoPossessAI for spawned Pawns. Check the monster Blueprint defaults."));
			Result = EDataValidationResult::Invalid;
		}
	}

	const UTerSpawnAppearance_SpawnAnim* SpawnAnim = Cast<UTerSpawnAppearance_SpawnAnim>(SpawnAppearance.LoadSynchronous());
	const ATerDropPod* PodDefaults = Class ? Cast<ATerDropPod>(Class->GetDefaultObject()) : nullptr;
	if (!EnemyClass.IsNull() && ((PodDefaults != nullptr) != (SpawnAnim != nullptr)))
	{
		Context.AddError(NSLOCTEXT("TerEnemySpawner", "InvalidDropPodPair", "EnemyClass must pair a DropPod with a SpawnAnim definition."));
		Result = EDataValidationResult::Invalid;
	}
	else if (PodDefaults && SpawnAnim->Sequence)
	{
		const auto CheckBinding = [&Context, SpawnAnim](FName Tag)
		{
			if (SpawnAnim->Sequence->FindBindingsByTag(Tag).IsEmpty())
			{
				Context.AddWarning(FText::Format(
					NSLOCTEXT("TerEnemySpawner", "MissingSpawnBinding", "Spawn animation sequence has no binding tagged {0}."),
					FText::FromName(Tag)));
			}
		};

		CheckBinding(SpawnAnim->SpawnedActorBindingTag);
		const FString SummonPrefix = SpawnAnim->SummonBindingTagPrefix.ToString();
		for (int32 Index = 0; Index < PodDefaults->Summons.Num(); ++Index)
		{
			CheckBinding(FName(*FString::Printf(TEXT("%s%d"), *SummonPrefix, Index)));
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
