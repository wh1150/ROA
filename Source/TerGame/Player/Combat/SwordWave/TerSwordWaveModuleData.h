#pragma once

#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#include "Player/Combat/SwordWave/TerSwordWaveTypes.h"
#include "UObject/SoftObjectPtr.h"
#include "TerSwordWaveModuleData.generated.h"

class ATerSwordWaveActor;

/** Enables the existing Sword Wave notifies for the Burst this module is equipped on. */
UCLASS(BlueprintType, meta=(DisplayName="Sword Wave Module"))
class TERGAME_API UTerSwordWaveModuleData : public UTerBurstSlotUpgradeModuleData
{
	GENERATED_BODY()

public:
	UTerSwordWaveModuleData();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave|Slash")
	TSoftClassPtr<ATerSwordWaveActor> SlashSmall;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave|Slash")
	TSoftClassPtr<ATerSwordWaveActor> SlashMedium;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave|Slash")
	TSoftClassPtr<ATerSwordWaveActor> SlashLarge;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave|Thrust")
	TSoftClassPtr<ATerSwordWaveActor> ThrustSmall;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave|Thrust")
	TSoftClassPtr<ATerSwordWaveActor> ThrustMedium;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sword Wave|Thrust")
	TSoftClassPtr<ATerSwordWaveActor> ThrustLarge;

	/** Returns only an already-loaded class. Empty or not-yet-loaded entries do not fire. */
	TSubclassOf<ATerSwordWaveActor> GetProjectileClass(FGameplayTag SwordWaveTag) const;
	const TSoftClassPtr<ATerSwordWaveActor>* FindProjectileClass(FGameplayTag SwordWaveTag) const;
	virtual void GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const override;
};
