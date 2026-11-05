#pragma once

#include "Components/ActorComponent.h"
#include "TerGaitStateComponent.generated.h"

UENUM(BlueprintType)
enum class ETerGaitLegPhase : uint8
{
	Planted,    // 땅을 딛고 월드에 고정
	Swinging,   // 절차적 걸음으로 들려 있음
	Animated,   // 애니메이션(공격 몽타주 등)이 다리를 맡는 중
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerGaitLegState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Gait")
	FName FootBone;

	UPROPERTY(BlueprintReadOnly, Category="Gait")
	ETerGaitLegPhase Phase = ETerGaitLegPhase::Planted;

	// 걸음 진행도 0~1. 디딘 상태면 1.
	UPROPERTY(BlueprintReadOnly, Category="Gait")
	float SwingAlpha = 1.0f;

	// AnimLeg 커브 값 0~1.
	UPROPERTY(BlueprintReadOnly, Category="Gait")
	float AnimWeight = 0.0f;

	// 절차적 걸음이 정한 발 위치(월드). 디딘 상태면 디딤 위치, 걸음 중이면 지금 발 위치.
	UPROPERTY(BlueprintReadOnly, Category="Gait")
	FVector FootLocation = FVector::ZeroVector;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerGaitLegPlantedSignature, int32, LegIndex);

// 절차적 걸음 노드(Ter Procedural Gait)가 매 프레임 게임 스레드에서 다리 상태를 올려 두는 곳.
// 공격 GA가 "이 다리가 지금 딛고 있나"를 묻거나 착지를 기다릴 때 쓴다. 다리 번호는 노드의 Legs 순서다.
UCLASS(ClassGroup=(Boss), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerGaitStateComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerGaitStateComponent();

	UFUNCTION(BlueprintPure, Category="Gait")
	int32 GetLegCount() const { return Legs.Num(); }

	UFUNCTION(BlueprintPure, Category="Gait")
	bool GetLegState(int32 LegIndex, FTerGaitLegState& OutState) const;

	// foot 뼈 이름으로 다리 번호를 찾는다. 없으면 -1.
	UFUNCTION(BlueprintPure, Category="Gait")
	int32 FindLegIndex(FName FootBone) const;

	UFUNCTION(BlueprintPure, Category="Gait")
	bool IsLegPlanted(int32 LegIndex) const;

	// 다리 찍기: 이 다리를 몽타주의 LegAttack 커브로 TargetWorld(바닥 높이는 노드가 맞춘다)까지 움직인다.
	// 목표는 매 프레임 바꿔도 된다(추적). ClearAttackLeg 전까지 유지된다.
	UFUNCTION(BlueprintCallable, Category="Gait")
	void SetAttackLeg(int32 LegIndex, FVector TargetWorld);

	UFUNCTION(BlueprintCallable, Category="Gait")
	void ClearAttackLeg();

	UFUNCTION(BlueprintPure, Category="Gait")
	int32 GetAttackLeg() const { return AttackLeg; }

	UFUNCTION(BlueprintPure, Category="Gait")
	FVector GetAttackTarget() const { return AttackTarget; }

	// 절차적 걸음으로 들렸던 다리가 땅에 닿은 순간.
	UPROPERTY(BlueprintAssignable, Category="Gait")
	FTerGaitLegPlantedSignature OnLegPlanted;

	// 게임 스레드에서 노드가 호출한다.
	void PublishLegStates(TConstArrayView<FTerGaitLegState> NewLegs);

private:
	TArray<FTerGaitLegState> Legs;
	int32 AttackLeg = INDEX_NONE;
	FVector AttackTarget = FVector::ZeroVector;
};
