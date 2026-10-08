#pragma once

#include "Components/ActorComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayTagContainer.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerComboComponent.generated.h"

class UAbilitySystemComponent;
class UTerAnimNotifyState_CanDash;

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
	bool IsAttacking() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	FGameplayTag GetActionState() const { return ActionState; }

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	FGameplayTagContainer GetActionWindows() const { return ActionWindows; }

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	ETerComboState GetComboState() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	bool IsInputBufferOpen() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	bool CanDash() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	int32 GetComboIndex() const { return AttackHistory.Num(); }

	FGameplayAbilitySpecHandle GetPendingAbility() const { return PendingAbility; }

	/** Weapon slot of the most recent attack; None until the first attack. */
	ETerEquipmentSlot GetLastAttackEquipmentSlot() const { return LastAttackEquipmentSlot; }
	void SetLastAttackEquipmentSlot(ETerEquipmentSlot EquipmentSlot) { LastAttackEquipmentSlot = EquipmentSlot; }

	UFUNCTION(BlueprintCallable, Category="Combat|Combo")
	void ResetCombo();

	void BeginAttack(ETerAttackInput AttackInput);
	FGameplayAbilitySpecHandle FinishAttack(bool bWasCancelled);
	void QueueAttack(FGameplayAbilitySpecHandle AbilityHandle);
	void OpenInputBuffer();
	void OpenTransition();
	void EnterCanMove();
	void OpenDash();
	void BeginDashWindow(const UTerAnimNotifyState_CanDash* Source);
	void EndDashWindow(const UTerAnimNotifyState_CanDash* Source);

	UFUNCTION(BlueprintCallable, Category="Combat|Combo")
	bool RequestMovement();
	bool RequestDash();
	/** Guard cancels attacks in the same windows as dash. */
	bool RequestGuard();

	FSimpleMulticastDelegate OnTransitionReady;
	FSimpleMulticastDelegate OnCanMove;
	FSimpleMulticastDelegate OnMovementRequested;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleInstanceOnly, Category="Combat|Combo")
	FGameplayTag ActionState;

	UPROPERTY(VisibleInstanceOnly, Category="Combat|Combo")
	FGameplayTagContainer ActionWindows;

	void SetActionState(FGameplayTag State, const FGameplayTagContainer& Windows);
	void UpdateDashWindow();

	TArray<ETerAttackInput> AttackHistory;
	ETerAttackInput CurrentAttackInput = ETerAttackInput::Weak;
	ETerEquipmentSlot LastAttackEquipmentSlot = ETerEquipmentSlot::None;
	FGameplayAbilitySpecHandle PendingAbility;
	TWeakObjectPtr<UAbilitySystemComponent> StateAbilitySystem;
	TSet<const UTerAnimNotifyState_CanDash*> ActiveDashWindows;
	bool bDashAllowedUntilAttackEnd = false;
};
