#pragma once

#include "Engine/DataAsset.h"
#include "TerAttackTypes.h"
#include "TerAttackMotionPreset.generated.h"

class UTerAttackMotionData;

UCLASS(BlueprintType)
class TERGAME_API UTerAttackMotionPreset : public UDataAsset
{
	GENERATED_BODY()

public:
	UTerAttackMotionPreset();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack")
	TMap<ETerAttackType, TObjectPtr<UTerAttackMotionData>> AttackMotions;

	UFUNCTION(BlueprintPure, Category="Combat|Attack")
	UTerAttackMotionData* GetAttackData(ETerAttackType AttackType) const;

	UTerAttackMotionPreset* CreateRuntimeCopy(UObject* Outer) const;

	virtual void PostLoad() override;

private:
	// Load-only fields for migrating existing presets into AttackMotions.
	UPROPERTY()
	TObjectPtr<UTerAttackMotionData> Weak1;

	UPROPERTY()
	TObjectPtr<UTerAttackMotionData> Weak2;

	UPROPERTY()
	TObjectPtr<UTerAttackMotionData> Strong1;

	UPROPERTY()
	TObjectPtr<UTerAttackMotionData> Strong2;
};
