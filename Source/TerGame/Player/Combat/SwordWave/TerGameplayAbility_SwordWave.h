#pragma once

#include "AbilitySystem/TerGameplayAbility_EquipmentScript.h"
#include "TerGameplayAbility_SwordWave.generated.h"

class UTerSwordWaveModuleData;

/** Routes Sword Wave notify requests only to the module equipped on the active Burst. */
UCLASS()
class TERGAME_API UTerGameplayAbility_SwordWave : public UTerGameplayAbility_EquipmentScript
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_SwordWave();
	virtual void GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const override;

protected:
	virtual bool StartScript(FName ItemRowName, FGameplayTag SetTag) override;
	virtual void StopScript() override;
	virtual void HandleScriptEvent(FGameplayTag EventTag, const FGameplayEventData& Payload) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTerSwordWaveModuleData> Module;

	int32 BurstNumber = 0;
};
