#pragma once

#include "Interaction/Action/TerInteractionAction.h"
#include "TerInteractionAction_Chest.generated.h"

class UTerItemDefinition;

USTRUCT(BlueprintType)
struct FTerChestItemGrant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="ChestItem")
	TObjectPtr<UTerItemDefinition> Definition;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="ChestItem", meta=(ClampMin="1"))
	int32 Quantity = 1;
};

/** Grants the authored contents once for the lifetime of this instanced action. */
UCLASS(Blueprintable, EditInlineNew)
class TERGAME_API UTerInteractionAction_Chest : public UTerInteractionAction
{
	GENERATED_BODY()

public:
	UTerInteractionAction_Chest();

	virtual bool CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const override;
	virtual void Execute_Implementation(ATerCharacter* Interactor, AActor* Target) override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

	UFUNCTION(BlueprintPure, Category="Ter|Interaction")
	bool IsOpened() const { return bOpened; }

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="ChestAction")
	TArray<FTerChestItemGrant> Items;

	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category="ChestAction")
	bool bOpened = false;
};
