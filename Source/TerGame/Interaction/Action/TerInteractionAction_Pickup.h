#pragma once

#include "Interaction/Action/TerInteractionAction.h"
#include "TerInteractionAction_Pickup.generated.h"

/** Grants the target pickup's items to the interacting player's authority-owned inventory. */
UCLASS(Blueprintable, EditInlineNew)
class TERGAME_API UTerInteractionAction_Pickup : public UTerInteractionAction
{
	GENERATED_BODY()

public:
	UTerInteractionAction_Pickup();

	virtual bool CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const override;
	virtual bool Execute_Implementation(ATerCharacter* Interactor, AActor* Target) override;
	virtual bool ShouldBroadcastCompleted() const override;
};
