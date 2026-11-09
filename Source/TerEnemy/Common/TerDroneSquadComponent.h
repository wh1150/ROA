#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerDroneSquadComponent.generated.h"

class ATerStrafeDrone;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerDroneSquadDroneEvent, ATerStrafeDrone*, Drone);

/**
 * 모체가 거느리는 드론 분대. 정해진 재고만큼 드론을 내보내고, 동시에 떠 있는 수를 제한한다.
 * 떠 있는 드론은 모체 위 고리 대형을 돌며, 공격권을 받은 드론만 기총소사를 한다.
 * 추락해 사라진 드론 액터는 풀에 돌려 재사용한다.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERENEMY_API UTerDroneSquadComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerDroneSquadComponent();

	/** 전투 시작. 재고가 남아 있는 동안 드론을 내보낸다. */
	UFUNCTION(BlueprintCallable, Category="DroneSquad")
	void StartSquad(AActor* Target);

	/** 전투 종료(모체 파괴 등). 떠 있는 드론은 전원이 끊겨(LED 점멸 → 소등, 팬 정지) 모두 추락한다. */
	UFUNCTION(BlueprintCallable, Category="DroneSquad")
	void StopSquad();

	/** 모체가 맞았을 때. 잠시 동안 공격권 대기 시간이 줄어든다. */
	void NotifyOwnerAttacked();

	UFUNCTION(BlueprintPure, Category="DroneSquad")
	int32 GetRemainingDrones() const { return RemainingDrones; }

	/** 드론이 소환될 때(해치 열기 연출 등). */
	UPROPERTY(BlueprintAssignable, Category="DroneSquad")
	FTerDroneSquadDroneEvent OnDroneLaunched;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad")
	TSubclassOf<ATerStrafeDrone> DroneClass;

	/** 한 전투에서 내보낼 수 있는 총 드론 수. -1이면 무제한이며 남은 수도 -1을 반환한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad", meta=(ClampMin="-1"))
	int32 TotalDrones = 15;

	/** 동시에 떠 있는 최대 수. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad", meta=(ClampMin="1", ClampMax="8"))
	int32 MaxActive = 5;

	/** 전투 시작 직후 드론을 한 대씩 내보내는 간격. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad", meta=(Units="s"))
	float LaunchInterval = 0.25f;

	/** 드론이 추락한 뒤 다음 드론이 나오기까지. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad", meta=(Units="s"))
	float RespawnDelay = 4.0f;

	/** 모체 본체 컴포넌트 이름(BP). 드론은 이 안에서 위로 사출되고, 대형도 이 크기를 기준으로 잡는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad")
	FName BodyComponentName = TEXT("Body");

	// --------- 대형 ---------
	// 대상 쪽에서 볼 때 모체 좌우에 띠 모양으로 늘어선다. 모체 뒤로는 가지 않는다.
	/** 본체 표면에서 첫 슬롯까지의 수평 간격. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Formation", meta=(Units="cm"))
	float SlotClearance = 250.0f;

	/** 같은 쪽 슬롯끼리의 수평 간격. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Formation", meta=(Units="cm"))
	float SlotSpacing = 380.0f;

	/** 슬롯을 모체 중심보다 대상 쪽으로 당기는 거리. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Formation", meta=(Units="cm"))
	float SlotForward = 150.0f;

	/** 대형 띠의 아래·위 높이: 본체 세로 지름의 아래에서부터 비율(0=바닥, 1=꼭대기). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Formation", meta=(ClampMin="0", ClampMax="1.5"))
	float BandBottomRatio = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Formation", meta=(ClampMin="0", ClampMax="1.5"))
	float BandTopRatio = 1.0f;

	/** 드론이 비껴갈 모체 구의 여유(본체 반지름에 더한다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Formation", meta=(Units="cm"))
	float AvoidMargin = 130.0f;

	// --------- 공격권 ---------
	/** 기총소사가 끝난 뒤 다음 공격권까지(최소~최대 무작위). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Attack", meta=(Units="s"))
	float StrafeCooldownMin = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Attack", meta=(Units="s"))
	float StrafeCooldownMax = 4.0f;

	/** 모체가 최근에 맞았으면 대기 시간에 이 배율을 곱한다(모체를 때리는 동안 더 자주 덮친다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Attack", meta=(ClampMin="0", ClampMax="1"))
	float PressuredCooldownScale = 0.4f;

	/** 모체 피격 후 이 시간 동안 '압박 중'으로 본다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Attack", meta=(Units="s"))
	float PressureWindow = 2.0f;

	/** 4대 이상 떠 있을 때 반대편 드론이 0.3초 뒤 교차 기총소사에 합류할 확률. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Attack", meta=(ClampMin="0", ClampMax="1"))
	float SecondStraferChance = 0.35f;

	/** 이 수평 거리보다 가까운 드론은 공격권을 받지 않는다(급강하 방지). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Attack", meta=(Units="cm"))
	float MinStrafeStartDistance = 700.0f;

	/** 기총소사와 독립된 조준 공격. 동시에 한 대만 조준·연사한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Aimed Attack", meta=(ClampMin="0.1", Units="s"))
	float AimedAttackCooldown = 5.0f;

private:
	ATerStrafeDrone* AcquireDrone();
	USceneComponent* FindOwnerComponent(FName Name) const;
	FVector GetBodyCenter() const;
	/** 모체에서 대상을 향하는 수평 방향(대상이 없으면 모체 정면). */
	FVector GetFacingDirection() const;
	bool IsSlotTaken(int32 Slot, const ATerStrafeDrone* Except) const;
	/** 해당 쪽(0=오른쪽, 1=왼쪽)에서 비어 있는 가장 안쪽 슬롯. */
	int32 FindFreeSlot(int32 Side, const ATerStrafeDrone* Except) const;
	/** 해당 쪽에 자리 잡은 살아 있는 드론 수. */
	int32 CountSide(int32 Side, const ATerStrafeDrone* Except) const;
	void LaunchDrone();
	void UpdateFormation(float DeltaTime);
	void UpdateAttackToken();
	int32 FindStrafeCandidate(int32 Side) const;
	bool StartStrafe(int32 Index, AActor* TargetActor, const FVector* FixedTargetLocation = nullptr);
	void UpdateAimedAttack();
	float RollCooldown() const;
	void HandleStrafeFinished(ATerStrafeDrone* Drone);
	void HandleDroneDowned(ATerStrafeDrone* Drone);

	UPROPERTY(Transient)
	TArray<TObjectPtr<ATerStrafeDrone>> Drones;

	/** Drones와 같은 순서. 대형 슬롯(짝수=대상 기준 오른쪽, 홀수=왼쪽). 공격하면 반대편 슬롯으로 옮긴다. */
	TArray<int32> DroneSlots;

	/** Drones와 같은 순서. 지금 쪽에 자리 잡은 시각. 같은 쪽에서는 오래 있던 드론이 먼저 공격한다. */
	TArray<float> DroneSlotTimes;

	TWeakObjectPtr<AActor> Target;
	/** 반대편 후속 드론은 출격 전까지 조준 공격에 배정하지 않는다. */
	TWeakObjectPtr<ATerStrafeDrone> PendingStrafeDrone;
	FVector PendingStrafeTargetLocation = FVector::ZeroVector;
	float PendingStrafeTime = 0.0f;
	bool bActive = false;
	int32 RemainingDrones = 0;
	float NextLaunchTime = 0.0f;
	float NextStrafeTime = 0.0f;
	float NextAimedAttackTime = 0.0f;
	float LastOwnerHitTime = -1000.0f;
	/** 본체 세로 반지름(회전 무시, 스케일 반영). */
	float BodyHalfHeight = 0.0f;
};
