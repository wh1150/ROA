#pragma once

#include "UObject/Interface.h"
#include "Interaction/TerInteractionTypes.h"
#include "TerInteractable.generated.h"

class ATerCharacter;

UINTERFACE(BlueprintType)
class TERGAME_API UTerInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Interaction candidates are detected by OverlapMultiByObjectType using TerObjectType::Interactable.
 * Implementers need a primitive with this object type; ATerInteractableActor provides InteractionBounds.
 */
class TERGAME_API ITerInteractable
{
	GENERATED_BODY()

public:
	/** False means a required approach could not be planned. The default skips walking. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Interaction|Approach")
	bool TryGetInteractionApproachPlan(const ATerCharacter* Interactor, const FTerInteractionOption& Option, FTerInteractionApproachPlan& OutPlan) const;

	virtual bool TryGetInteractionApproachPlan_Implementation(const ATerCharacter* Interactor,
		const FTerInteractionOption& Option, FTerInteractionApproachPlan& OutPlan) const
	{
		OutPlan = FTerInteractionApproachPlan();
		return true;
	}

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Interaction")
	bool CanInteract(const ATerCharacter* Interactor) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Interaction")
	void GetInteractionOptions(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Interaction")
	bool ExecuteInteractionOption(ATerCharacter* Interactor, const FTerInteractionOption& Option);
};
