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

class TERGAME_API ITerInteractable
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Interaction")
	bool CanInteract(const ATerCharacter* Interactor) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Interaction")
	void GetInteractionOptions(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Interaction")
	bool ExecuteInteractionOption(ATerCharacter* Interactor, const FTerInteractionOption& Option);
};
