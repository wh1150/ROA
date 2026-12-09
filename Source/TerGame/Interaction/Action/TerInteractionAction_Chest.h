#pragma once

#include "GameFramework/GameplayMessageSubsystem.h"
#include "Interaction/Action/TerInteractionAction.h"
#include "Items/TerItemGrant.h"
#include "TerInteractionAction_Chest.generated.h"

class ATerItemPickupActor;
class UTerWorldProgressComponent;
struct FTerWorldResetMessage;

/** Opens the chest and records completion when its pickup is collected. */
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
	bool IsOpened() const
	{
		return bOpened;
	}

protected:
	virtual void OnTargetBeginPlay(AActor* Target) override;
	virtual void OnTargetEndPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="ChestAction")
	TArray<FTerItemGrant> Items;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="ChestAction", meta=(ClampMin="0"))
	int32 Nux = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="ChestAction")
	TSubclassOf<ATerItemPickupActor> PickupClass;

	UPROPERTY(VisibleInstanceOnly, Transient, BlueprintReadOnly, Category="ChestAction")
	bool bOpened = false;

private:
	UFUNCTION()
	void HandleProgressResolved(bool bCompleted);

	UFUNCTION()
	void HandlePickupDestroyed(AActor* Actor);

	void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void HandlePickupCollected(ATerItemPickupActor* Pickup);
	void ApplyProgressState(bool bCompleted);
	void DestroyPendingPickup();

	TWeakObjectPtr<AActor> TargetActor;
	TWeakObjectPtr<UTerWorldProgressComponent> ProgressComponent;
	TWeakObjectPtr<ATerItemPickupActor> PendingPickup;
	FGameplayMessageListenerHandle ResetListener;
	FDelegateHandle PickupCollectedHandle;
	uint32 StateRevision = 0;
	bool bOpening = false;
	bool bCollected = false;
	bool bProgressResolved = false;
};
