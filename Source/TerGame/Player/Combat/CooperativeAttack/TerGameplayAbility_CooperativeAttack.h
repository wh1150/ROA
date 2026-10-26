#pragma once

#include "AbilitySystem/TerGameplayAbility_EquipmentScript.h"
#include "TerGameplayAbility_CooperativeAttack.generated.h"

class ATerCooperativeAttackActor;
class UTerCooperativeAttackModuleData;
class UTerCooperativeAttackPattern;

/** Routes the equipped Burst's events to the shared cooperative attack actor. */
UCLASS()
class TERGAME_API UTerGameplayAbility_CooperativeAttack : public UTerGameplayAbility_EquipmentScript
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_CooperativeAttack();
	virtual void GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const override;

protected:
	virtual bool StartScript(FName ItemRowName, FGameplayTag SetTag) override;
	virtual void StopScript() override;
	virtual void HandleScriptEvent(FGameplayTag EventTag, const FGameplayEventData& Payload) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTerCooperativeAttackModuleData> Module;

	UPROPERTY(Transient)
	TObjectPtr<UTerCooperativeAttackPattern> MotionPattern;

	TWeakObjectPtr<ATerCooperativeAttackActor> RequestedActor;
	int32 BurstNumber = 0;
	bool bBurstActive = false;
};
