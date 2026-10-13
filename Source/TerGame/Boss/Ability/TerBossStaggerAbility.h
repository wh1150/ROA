#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "TerBossStaggerAbility.generated.h"

class UAnimMontage;

// Poise Break의 경직 Montage. 종료 후 Poise 복구는 BossBaseCharacter가 처리한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UBossStaggerAbility : public UTerGameplayAbility
{
	GENERATED_BODY()

public:
	UBossStaggerAbility();
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UAnimMontage> StaggerMontage;

private:
	UFUNCTION()
	void OnMontageCompleted();

	UFUNCTION()
	void OnMontageCancelled();
};
