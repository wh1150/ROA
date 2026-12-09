#pragma once

#include "TerComboComponent.h"
#include "Engine/TimerHandle.h"
#include "TerChargeComboComponent.generated.h"

class UGameplayAbility;
class UAbilityTask_PlayMontageAndWait;
class UAnimMontage;
class UTerChargeMotionData;
class UNiagaraSystem;

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerChargeComboComponent : public UTerComboComponent
{
	GENERATED_BODY()

public:
	virtual void OpenTransition() override;
	virtual void EnterCanMove() override;
	virtual FGameplayAbilitySpecHandle FinishAttack(bool bWasCancelled) override;
	virtual void ResetCombo() override;
	virtual bool CanDash() const override;
	virtual bool RequestDash() override;
	virtual bool RequestGuard() override;
	virtual bool RequestMovement() override;
	virtual ETerComboState GetComboState() const override;

	UFUNCTION(BlueprintPure, Category="Combat|Charge")
	bool IsChargeAvailable() const;

	UFUNCTION(BlueprintPure, Category="Combat|Charge")
	bool IsChargeActive() const;

	UFUNCTION(BlueprintPure, Category="Combat|Charge")
	bool IsChargeComplete() const { return bChargeComplete; }

	UFUNCTION(BlueprintPure, Category="Combat|Charge")
	bool IsCurrentAttackCharged() const { return bCurrentAttackCharged; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Charge", meta=(ClampMin="0.01"))
	float ChargeInputWindow = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Charge", meta=(ClampMin="0.0"))
	float ChargeInputHoldTime = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Charge|Feedback")
	TObjectPtr<UNiagaraSystem> ChargeCompleteEffect = nullptr;

	void PlayChargeMotion(UGameplayAbility* Ability, const UTerChargeMotionData* MotionData);
	void StopChargeMotion();

	bool BeginChargeInput();
	void PrepareAttack(bool bChargeRequested);
	const TArray<ETerAttackInput>& GetCachedAttackInputs() const { return CachedAttackInputs; }
	bool ShouldSkipChargeInputHold() const { return bChargeFromHeldAttack; }
	bool BeginCharge();
	void CompleteCharge();
	void BeginReleasedAttack(ETerAttackInput Input, bool bCharged);

protected:
	virtual void OnBurstGraceExpired() override;
	virtual void RestartWeakCombo() override;
	virtual void GetActionDetailTags(FGameplayTagContainer& OutTags) const override;

private:
	void ResetCachedAttackInputs();
	void ClearChargeOpportunity();
	void OnChargeWindowExpired();
	void PlayChargeMontage(UAnimMontage* Montage, bool bLoop);
	void StopChargeMontage();

	UFUNCTION()
	void OnChargeStartCompleted();

	UFUNCTION()
	void OnChargeMotionCancelled();

	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> ChargeMontageTask;

	TWeakObjectPtr<UGameplayAbility> ChargeAbility;
	TWeakObjectPtr<const UTerChargeMotionData> ChargeMotionData;

	FTimerHandle ChargeWindowTimer;
	TArray<ETerAttackInput> ChargeAttackHistory;
	TArray<ETerAttackInput> CachedAttackInputs;
	double ChargeWindowEnd = 0.0;
	bool bChargeAvailable = false;
	bool bChargeFromHeldAttack = false;
	bool bChargeComplete = false;
	bool bCurrentAttackCharged = false;
};
