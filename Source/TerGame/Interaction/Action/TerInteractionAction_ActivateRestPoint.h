#pragma once

#include "GameFramework/GameplayMessageSubsystem.h"
#include "Interaction/Action/TerInteractionAction.h"
#include "TerInteractionAction_ActivateRestPoint.generated.h"

class UTerWorldProgressComponent;
struct FTerWorldResetMessage;

UCLASS(Blueprintable, EditInlineNew)
class TERGAME_API UTerInteractionAction_ActivateRestPoint : public UTerInteractionAction
{
	GENERATED_BODY()

public:
	UTerInteractionAction_ActivateRestPoint();

	virtual bool CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const override;
	virtual bool Execute_Implementation(ATerCharacter* Interactor, AActor* Target) override;

	UFUNCTION(BlueprintPure, Category="Ter|Rest")
	static bool IsRestPointActive(const AActor* RestPoint);

protected:
	virtual void OnTargetBeginPlay(AActor* Target) override;
	virtual void OnTargetEndPlay() override;

private:
	UFUNCTION()
	void HandleProgressResolved(bool bCompleted);

	void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);
	void ApplyProgressState(bool bCompleted, bool bReapplyPresentation);
	void PresentActivation(AActor* Target, bool bImmediate) const;

	UPROPERTY(VisibleInstanceOnly, Transient, Category="Ter|Rest")
	bool bActivated = false;

	TWeakObjectPtr<AActor> TargetActor;
	TWeakObjectPtr<UTerWorldProgressComponent> ProgressComponent;
	FGameplayMessageListenerHandle ResetListener;
};
