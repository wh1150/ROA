#pragma once

#include "AbilitySystemInterface.h"
#include "GameplayTagContainer.h"
#include "ModularPlayerController.h"
#include "TerPlayerController.generated.h"

class UAbilitySystemComponent;
class UTerAbilitySystemComponent;
class UTerInputConfig;

/**
 * Ter PlayerController. Registers the input config mappings per possession and
 * routes ability input to the PlayerState ASC by InputTag.
 */
UCLASS()
class TERGAME_API ATerPlayerController : public AModularPlayerController, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ATerPlayerController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~End of IAbilitySystemInterface

	UFUNCTION(BlueprintPure, Category="Ter|AbilitySystem")
	UTerAbilitySystemComponent* GetTerAbilitySystemComponent() const;

protected:
	//~APlayerController interface
	virtual void SetupInputComponent() override;
	//~End of APlayerController interface

	//~AController interface
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	//~End of AController interface

private:
	void AddInputMappings();
	void RemoveInputMappings();

	void Input_AbilityInputTagPressed(FGameplayTag InputTag);
	void Input_AbilityInputTagReleased(FGameplayTag InputTag);
	void Input_LockOn();

	UPROPERTY(EditDefaultsOnly, Category="Ter|Input")
	TObjectPtr<const UTerInputConfig> InputConfig;
};
