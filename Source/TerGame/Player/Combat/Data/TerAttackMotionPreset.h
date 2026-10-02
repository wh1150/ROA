#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerAttackTypes.h"
#include "TerAttackMotionPreset.generated.h"

class UTerAttackMotionData;

UCLASS(BlueprintType)
class TERGAME_API UTerAttackMotionPreset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack", meta=(Categories="Ter.Item.Equipment"))
	TMap<FGameplayTag, TObjectPtr<UTerAttackMotionData>> AttackMotionsByTag;

	UFUNCTION(BlueprintPure, Category="Combat|Attack")
	UTerAttackMotionData* GetAttackData(FGameplayTag AttackTag) const;

	UTerAttackMotionPreset* CreateRuntimeCopy(UObject* Outer) const;

private:
	// Load-only fields for migrating existing presets into AttackMotionsByTag.
	UPROPERTY()
	TObjectPtr<UTerAttackMotionData> Weak1;

	UPROPERTY()
	TObjectPtr<UTerAttackMotionData> Weak2;

	UPROPERTY()
	TObjectPtr<UTerAttackMotionData> Strong1;

	UPROPERTY()
	TObjectPtr<UTerAttackMotionData> Strong2;
};
