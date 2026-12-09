#pragma once

#include "Interaction/Action/TerInteractionAction.h"
#include "TerInteractionAction_SetActive.generated.h"

UCLASS(meta=(DisplayName="Set Event Active"))
class TERGAME_API UTerInteractionAction_SetActive : public UTerInteractionAction
{
	GENERATED_BODY()

public:
	UTerInteractionAction_SetActive();

	virtual bool CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const override;
	virtual bool Execute_Implementation(ATerCharacter* Interactor, AActor* Target) override;

	/** Lets a target that names this interaction from its own side join Targets at runtime. */
	void AddTarget(AActor* EventTarget) { Targets.AddUnique(EventTarget); }

protected:
	/** Placed actors that implement TerEventActivatable. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Set Active Action")
	TArray<TObjectPtr<AActor>> Targets;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Set Active Action")
	bool bActive = true;
};
