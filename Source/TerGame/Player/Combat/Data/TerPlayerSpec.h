#pragma once

#include "Engine/DataAsset.h"
#include "TerAttackTypes.h"
#include "TerPlayerSpec.generated.h"

class UTerAttackMotionData;
class UTerAttackMotionPreset;

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerSpec
{
	GENERATED_BODY()

public:
	const UTerAttackMotionPreset* GetDefaultAttackPreset() const { return DefaultAttackPreset; }

	UTerAttackMotionPreset* GetCurrentAttackPreset() const { return CurrentAttackPreset; }

	UTerAttackMotionData* GetAttackData(ETerAttackType AttackType) const;

	void SetCurrentAttackPreset(const UTerAttackMotionPreset* Preset, UObject* Outer);

	void ResetCurrentAttackPreset(UObject* Outer);

private:
	UPROPERTY(EditDefaultsOnly, Category="Attack")
	TObjectPtr<UTerAttackMotionPreset> DefaultAttackPreset;

	UPROPERTY(Transient, VisibleAnywhere, Category="Attack")
	TObjectPtr<UTerAttackMotionPreset> CurrentAttackPreset;
};

// Retained to preserve existing Spec assets; runtime data lives in FTerPlayerSpec.
UCLASS(BlueprintType)
class TERGAME_API UTerPlayerSpecLegacy : public UDataAsset
{
	GENERATED_BODY()

private:
	UPROPERTY(VisibleAnywhere, Category="Attack|Legacy")
	TObjectPtr<UTerAttackMotionPreset> DefaultAttackPreset;

	UPROPERTY(VisibleAnywhere, Category="Attack|Legacy", meta=(DisplayName="Legacy Attack Data"))
	TMap<ETerAttackType, FTerAttackData> Attacks;
};
