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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Weak|Jump", meta=(DisplayName="Jump Attack 1", ToolTip="시트의 JumpAttack_01에서 생성한 모션 데이터를 연결합니다. 데이터의 AttackTag는 Ter.Item.Equipment.Katana.Attack을 사용합니다."))
	FTerWeakAttackMotion JumpAttack;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Weak|Jump", meta=(ToolTip="시트의 JumpAttack_02에서 생성한 모션 데이터를 연결합니다. 데이터의 AttackTag는 Ter.Item.Equipment.Katana.Attack을 사용합니다. Combo Transition에서 첫 번째 공격과 번갈아 연결합니다."))
	FTerWeakAttackMotion JumpAttack2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Strong")
	TObjectPtr<UTerAttackMotionData> StrongAttack = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Attack|Strong|Jump", meta=(ToolTip="공중 우클릭에 대검으로 사용하는 상승·급강하 공격 데이터입니다. 몽타주에 Start, Loop, End 섹션이 필요합니다."))
	TObjectPtr<UTerAttackMotionData> JumpStrongAttack = nullptr;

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
