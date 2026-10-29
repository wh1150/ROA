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
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Interaction|Approach")
	bool RequiresInteractionApproach(const ATerCharacter* Interactor, const FTerInteractionOption& Option) const;

	virtual bool RequiresInteractionApproach_Implementation(const ATerCharacter* Interactor, const FTerInteractionOption& Option) const { return false; }

	/** World-space floor point and facing. The approach task adds capsule half-height. False while required means fail. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Interaction|Approach")
	bool TryGetInteractionApproachTransform(const ATerCharacter* Interactor, const FTerInteractionOption& Option, FTransform& OutTransform) const;

	virtual bool TryGetInteractionApproachTransform_Implementation(const ATerCharacter* Interactor, const FTerInteractionOption& Option, FTransform& OutTransform) const { return false; }

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Interaction")
	bool CanInteract(const ATerCharacter* Interactor) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Interaction")
	void GetInteractionOptions(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Interaction")
	bool ExecuteInteractionOption(ATerCharacter* Interactor, const FTerInteractionOption& Option);
};
