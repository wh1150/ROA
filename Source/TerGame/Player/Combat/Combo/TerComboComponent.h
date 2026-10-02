#pragma once

#include "Components/ActorComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerComboComponent.generated.h"

UENUM(BlueprintType)
enum class ETerComboState : uint8
{
	Attacking,
	InputBuffer,
	ComboTransition,
	CanMove
};

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerComboComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerComboComponent();

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	FGameplayTag ResolveAttack(ETerAttackInput Input) const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	bool IsAttacking() const { return bAttacking; }

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	ETerComboState GetComboState() const { return ComboState; }

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	bool IsInputBufferOpen() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	int32 GetComboIndex() const { return AttackHistory.Num(); }

	UFUNCTION(BlueprintCallable, Category="Combat|Combo")
	void ResetCombo();

	void BeginAttack(ETerAttackInput AttackInput);
	FGameplayAbilitySpecHandle FinishAttack(bool bWasCancelled);
	void QueueAttack(FGameplayAbilitySpecHandle AbilityHandle);
	void OpenInputBuffer();
	void OpenTransition();
	void EnterCanMove();

	FSimpleMulticastDelegate OnTransitionReady;
	FSimpleMulticastDelegate OnCanMove;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleInstanceOnly, Category="Combat|Combo")
	ETerComboState ComboState = ETerComboState::CanMove;

	TArray<ETerAttackInput> AttackHistory;
	ETerAttackInput CurrentAttackInput = ETerAttackInput::Weak;
	FGameplayAbilitySpecHandle PendingAbility;
	bool bAttacking = false;
	bool bDiscardAttackResult = false;
};
