#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "GameplayEffectTypes.h"
#include "BossAttackAbility.generated.h"

class UAnimMontage;

// Montage 공격의 공통 실행 기반. 준비 이동/특수 판정은 파생 Ability에서 확장한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UBossAttackAbility : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UBossAttackAbility();
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UAnimMontage> AttackMontage;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	bool bTrackDuringWindup = true;

	// Montage Notify가 보내는 Boss.Event 하위 이벤트. Hit/Parry 규칙은 실제 패턴에서 작성한다.
	UFUNCTION(BlueprintImplementableEvent, Category="Boss")
	void OnAttackEvent(const FGameplayEventData& EventData);

	// 취소로 Window End Notify가 생략되어도 파생 BP에서 판정/추가 상태를 정리한다.
	UFUNCTION(BlueprintImplementableEvent, Category="Boss")
	void OnAttackFinished(bool bWasCancelled);

protected:
	// C++ 파생 Ability용 이벤트 연결점. BP의 OnAttackEvent보다 먼저 호출된다.
	virtual void HandleBossEvent(const FGameplayEventData& EventData) {}

private:
	UFUNCTION()
	void OnMontageCompleted();

	UFUNCTION()
	void OnMontageCancelled();

	UFUNCTION()
	void OnGameplayEvent(FGameplayEventData EventData);

	bool bPreviousOrientRotationToMovement = false;
	bool bPreviousUseControllerDesiredRotation = false;
	bool bPreviousUseControllerRotationYaw = false;
	bool bMovementPolicySaved = false;
	bool bEndingAttack = false;
};
