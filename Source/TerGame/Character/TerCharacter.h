#pragma once

#include "AbilitySystemInterface.h"
#include "ModularCharacter.h"
#include "TerCharacter.generated.h"

class UAbilitySystemComponent;
class UTerAbilitySystemComponent;
class UTerCharacterMovementComponent;
class UTerWeaponPresentationComponent;
class UTerComboComponent;

/**
 * Ter player character. The PlayerState owns the Ability System Component;
 * this character becomes its avatar while possessed.
 */
UCLASS()
class TERGAME_API ATerCharacter : public AModularCharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ATerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~End of IAbilitySystemInterface

	UFUNCTION(BlueprintPure, Category="Ter|AbilitySystem")
	UTerAbilitySystemComponent* GetTerAbilitySystemComponent() const;

	UFUNCTION(BlueprintPure, Category="Ter|Character")
	UTerCharacterMovementComponent* GetTerCharacterMovement() const;

	UFUNCTION(BlueprintPure, Category="Ter|Character")
	UTerWeaponPresentationComponent* GetWeaponPresentationComponent() const { return WeaponPresentationComponent; }
	
	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerComboComponent* GetComboComponent() const { return ComboComponent; }

	//~APawn interface
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void OnRep_PlayerState() override;
	//~End of APawn interface

private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Combat", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerComboComponent> ComboComponent;

	void InitializeAbilitySystem();
	void UninitializeAbilitySystem();

	UPROPERTY(VisibleAnywhere, Category="Ter|Presentation")
	TObjectPtr<UTerWeaponPresentationComponent> WeaponPresentationComponent;
};
