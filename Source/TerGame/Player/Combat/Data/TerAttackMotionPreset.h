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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Weak", meta=(ToolTip="질주 중 최소 이동 속도를 만족했을 때 사용하는 카타나 약공격 모션과 재생 속도입니다."))
	FTerWeakAttackMotion SprintAttack;

	/** Montage sections: Start -> Loop -> End, with End selected by height or landing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Weak", meta=(ToolTip="공중에서 사용하는 카타나 약공격 모션과 재생 속도입니다. 몽타주에 Start, Loop, End 섹션이 필요하며 설정한 지면 높이에 도달하거나 착지하면 End로 전환합니다."))
	FTerWeakAttackMotion JumpAttack;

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
