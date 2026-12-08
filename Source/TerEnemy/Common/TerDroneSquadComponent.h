#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerDroneSquadComponent.generated.h"

class ATerStrafeDrone;
class USoundBase;

enum class ETerDroneSquadAttackPhase : uint8
{
	WaitingForStrafe,
	Strafing,
	WaitingForAimedAttack,
	AimedAttack
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerDroneSquadDroneEvent, ATerStrafeDrone*, Drone);

/**
 * 모체가 거느리는 드론 분대. 정해진 재고만큼 드론을 내보내고, 동시에 떠 있는 수를 제한한다.
 * 드론은 대상 중심의 구면 대형을 유지하고 기총소사와 조준사격을 순서대로 실행한다.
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

	/** 대상 사망 시 공격을 멈추고 정상 비행 중인 드론을 해치로 회수한다. */
	void RecallSquad();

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

	/** 드론을 하나 사출할 때마다. */
	UPROPERTY(EditDefaultsOnly, Category="DroneSquad|Sound")
	TObjectPtr<USoundBase> LaunchSound;

	/** 드론이 추락한 뒤 다음 드론이 나오기까지. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad", meta=(Units="s"))
	float RespawnDelay = 4.0f;

	/** 모체 본체 컴포넌트 이름(BP). 사출 위치와 본체 회피에만 사용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad")
	FName BodyComponentName = TEXT("Body");

	// --------- 대형 ---------
	/** 대상과 유지할 3D 거리. 모든 대기 슬롯은 이 반경의 구면 위에 있다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Formation", meta=(Units="cm", ClampMin="100"))
	float FormationRadius = 1400.0f;

	/** 구체를 향하는 기준축에서 가장 안쪽 슬롯까지의 수평 각도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Formation", meta=(Units="deg", ClampMin="0", ClampMax="75"))
	float FormationInnerAngle = 20.0f;

	/** 같은 쪽의 다음 슬롯까지 수평 각도. 높이는 위아래로 번갈아 배치한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Formation", meta=(Units="deg", ClampMin="0", ClampMax="30"))
	float FormationSlotAngle = 17.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Formation", meta=(Units="deg", ClampMin="0", ClampMax="80"))
	float FormationUpperElevation = 22.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Formation", meta=(Units="deg", ClampMin="0", ClampMax="80"))
	float FormationLowerElevation = 8.0f;

	/** 드론이 비껴갈 모체 구의 여유(본체 반지름에 더한다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Formation", meta=(Units="cm"))
	float AvoidMargin = 130.0f;

	// --------- 공격권 ---------
	/** 전투 시작 후 첫 기총소사까지의 준비 시간. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Attack", meta=(Units="s"))
	float InitialAttackDelay = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Attack", meta=(Units="s"))
	float StrafeToAimedDelay = 1.0f;

	/** 조준사격 종료 후 다음 기총소사까지. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Attack", meta=(Units="s"))
	float AimedToStrafeDelay = 2.0f;

	/** 반대편에도 공격 가능한 드론이 있을 때 0.3초 뒤 교차 기총소사에 합류할 확률. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Attack", meta=(ClampMin="0", ClampMax="1"))
	float SecondStraferChance = 0.65f;

	/** 가능하면 이 수평 거리 이상 떨어진 드론 중에서 고른다(급강하 방지). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneSquad|Attack", meta=(Units="cm"))
	float MinStrafeStartDistance = 700.0f;

private:
	friend class FTerDroneCarrierReengagementTest;
	void UpdateRecall();
	friend class FTerDroneCarrierAvoidanceTest;
	bool HasClearCarrierLine(const ATerStrafeDrone* Drone, const FVector& TargetPoint) const;
	friend class FTerDroneSquadTest;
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
	void CompactFormationSlots();
	FVector GetFormationPoint(int32 Slot, const FVector& TargetLocation) const;
	void UpdateFormation(float DeltaTime);
	void UpdateAttackPattern();
	void UpdateAttackToken();
	int32 FindStrafeCandidate(int32 Side) const;
	bool StartStrafe(int32 Index, AActor* TargetActor, const FVector* FixedTargetLocation = nullptr);
	void UpdateAimedAttack();
	void HandleStrafeFinished(ATerStrafeDrone* Drone);
	void HandleDroneDowned(ATerStrafeDrone* Drone);

	UPROPERTY(Transient)
	TArray<TObjectPtr<ATerStrafeDrone>> Drones;

	/** Drones와 같은 순서. 대형 슬롯(짝수=대상 기준 오른쪽, 홀수=왼쪽). 공격하면 반대편 슬롯으로 옮긴다. */
	TArray<int32> DroneSlots;

	TWeakObjectPtr<AActor> Target;
	TWeakObjectPtr<USceneComponent> BodyComponent;
	FVector FormationForward = FVector::ForwardVector;
	ETerDroneSquadAttackPhase AttackPhase = ETerDroneSquadAttackPhase::WaitingForStrafe;
	TWeakObjectPtr<ATerStrafeDrone> AimedAttacker;
	/** 반대편 후속 드론은 출격 전까지 조준 공격에 배정하지 않는다. */
	TWeakObjectPtr<ATerStrafeDrone> PendingStrafeDrone;
	FVector PendingStrafeTargetLocation = FVector::ZeroVector;
	float PendingStrafeTime = 0.0f;
	bool bActive = false;
	bool bRecalling = false;
	int32 RemainingDrones = 0;
	float NextLaunchTime = 0.0f;
	float NextAttackTime = 0.0f;
	/** 본체 세로 반지름(회전 무시, 스케일 반영). */
	float BodyHalfHeight = 0.0f;
};
