#pragma once

#include "Interaction/Action/TerInteractionAction.h"
#include "TerInteractionAction_Chest.generated.h"

class UTerItemDefinition;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerChestOpened, AActor*, Target);

USTRUCT(BlueprintType)
struct FTerChestItemGrant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="ChestItem")
	TObjectPtr<UTerItemDefinition> Definition;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="ChestItem", meta=(ClampMin="1"))
	int32 Quantity = 1;
};

/** Grants the authored contents once until Blueprint restores a different opened state. */
UCLASS(Blueprintable, EditInlineNew)
class TERGAME_API UTerInteractionAction_Chest : public UTerInteractionAction
{
	GENERATED_BODY()

public:
	UTerInteractionAction_Chest();

	virtual bool CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const override;
	virtual bool Execute_Implementation(ATerCharacter* Interactor, AActor* Target) override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

	UFUNCTION(BlueprintPure, Category="Ter|Interaction")
	bool IsOpened() const { return bOpened; }

	/** Restores state without granting items or firing OnOpened. Blueprint also restores its own visuals. */
	UFUNCTION(BlueprintCallable, Category="Ter|Interaction")
	void SetOpened(bool bInOpened) { bOpened = bInOpened; }

	/** Fired after all contents were granted successfully. Bind the actor's progress recording here. */
	UPROPERTY(BlueprintAssignable, Category="Ter|Interaction")
	FTerChestOpened OnOpened;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="ChestAction")
	TArray<FTerChestItemGrant> Items;

	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category="ChestAction")
	bool bOpened = false;
};
