#pragma once

#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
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
	CanMove,
	ChargeInput,
	Charging,
	Charged
};

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerComboComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerComboComponent();
	static UTerComboComponent* FindActiveCombo(const AActor* Actor);

	/** Time to preserve the weak combo after CanMove. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Combo", meta=(ClampMin="0.0", Units="s"))
	float ComboGraceTime = 0.3f;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	FGameplayTag ResolveAttack(ETerAttackInput Input) const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	bool IsAttacking() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	FGameplayTag GetActionState() const { return ActionState; }

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	FGameplayTagContainer GetActionWindows() const { return ActionWindows; }

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	virtual ETerComboState GetComboState() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	bool IsInputBufferOpen() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	virtual bool CanDash() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	int32 GetComboIndex() const { return AttackHistory.Num(); }

	FGameplayAbilitySpecHandle GetPendingAbility() const { return PendingAbility; }

	/** Weapon slot of the most recent attack; None until the first attack. */
	ETerEquipmentSlot GetLastAttackEquipmentSlot() const { return LastAttackEquipmentSlot; }
	void SetLastAttackEquipmentSlot(ETerEquipmentSlot EquipmentSlot) { LastAttackEquipmentSlot = EquipmentSlot; }

	UFUNCTION(BlueprintCallable, Category="Combat|Combo")
	virtual void ResetCombo();

	void BeginAttack(ETerAttackInput AttackInput);
	virtual FGameplayAbilitySpecHandle FinishAttack(bool bWasCancelled);
	void QueueAttack(FGameplayAbilitySpecHandle AbilityHandle);
	void OpenInputBuffer();
	virtual void OpenTransition();
	virtual void EnterCanMove();
	void OpenDash();
	void BeginDashWindow(const UTerAnimNotifyState_CanDash* Source);
	void EndDashWindow(const UTerAnimNotifyState_CanDash* Source);

	UFUNCTION(BlueprintCallable, Category="Combat|Combo")
	virtual bool RequestMovement();
	virtual bool RequestDash();
	/** Guard cancels attacks in the same windows as dash. */
	virtual bool RequestGuard();

	FSimpleMulticastDelegate OnTransitionReady;
	FSimpleMulticastDelegate OnCanMove;
	FSimpleMulticastDelegate OnMovementRequested;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnComboGraceExpired();
	bool IsComboGraceActive() const;
	void SetActionState(FGameplayTag State, const FGameplayTagContainer& Windows);
	TArray<ETerAttackInput> AttackHistory;
	ETerAttackInput CurrentAttackInput = ETerAttackInput::Weak;

private:
	UPROPERTY(VisibleInstanceOnly, Category="Combat|Combo")
	FGameplayTag ActionState;

	UPROPERTY(VisibleInstanceOnly, Category="Combat|Combo")
	FGameplayTagContainer ActionWindows;

	void UpdateDashWindow();
	FTimerHandle ComboGraceTimer;
	
	ETerEquipmentSlot LastAttackEquipmentSlot = ETerEquipmentSlot::None;
	FGameplayAbilitySpecHandle PendingAbility;
	TWeakObjectPtr<UAbilitySystemComponent> StateAbilitySystem;
	TSet<const UTerAnimNotifyState_CanDash*> ActiveDashWindows;
	bool bDashAllowedUntilAttackEnd = false;
};
