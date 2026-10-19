#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerAttackMotionPreset.generated.h"

class UTerAttackMotionData;

USTRUCT(BlueprintType)
struct TERGAME_API FTerWeakAttackMotion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack")
	TObjectPtr<UTerAttackMotionData> MotionData = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack", meta=(ClampMin="0.01", UIMin="0.1"))
	float PlayRate = 1.0f;
};

UCLASS(BlueprintType)
class TERGAME_API UTerAttackMotionPreset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Weak")
	FTerWeakAttackMotion WeakAttack1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Weak")
	FTerWeakAttackMotion WeakAttack2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Weak")
	FTerWeakAttackMotion WeakAttack3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Weak")
	FTerWeakAttackMotion WeakAttack4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Strong")
	TObjectPtr<UTerAttackMotionData> StrongAttack = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Burst", meta=(DisplayName="Burst After Weak 1"))
	TObjectPtr<UTerAttackMotionData> BurstAttack1 = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Burst", meta=(DisplayName="Burst After Weak 2"))
	TObjectPtr<UTerAttackMotionData> BurstAttack2 = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Burst", meta=(DisplayName="Burst After Weak 3"))
	TObjectPtr<UTerAttackMotionData> BurstAttack3 = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Burst", meta=(DisplayName="Burst After Weak 4"))
	TObjectPtr<UTerAttackMotionData> BurstAttack4 = nullptr;

	UFUNCTION(BlueprintPure, Category="Combat|Attack")
	UTerAttackMotionData* GetAttackData(FGameplayTag AttackTag) const;

	float GetAttackPlayRate(FGameplayTag AttackTag) const;
	void ApplyOverrides(const UTerAttackMotionPreset& Preset);
	UTerAttackMotionPreset* CreateRuntimeCopy(UObject* Outer) const;
	virtual void PostLoad() override;

private:
	const FTerWeakAttackMotion* FindWeakAttack(FGameplayTag AttackTag) const;

	// Serialized only to migrate presets saved before explicit attack slots.
	UPROPERTY()
	TMap<FGameplayTag, TObjectPtr<UTerAttackMotionData>> AttackMotionsByTag;
};
