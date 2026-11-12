#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerDroneStandaloneComponent.generated.h"

class ATerDroneGroup;
class ATerStrafeDrone;

/**
 * 레벨에 직접 배치한 드론(모체 분대 없이)의 행동. 배치 위치 주변을 순찰하다가 캐릭터가 시야에 들어오면
 * 분대 드론처럼 일정 거리를 두고 떠서 기총소사와 조준사격을 번갈아 쓴다. 기총소사로 내려올 때 올라탈 수 있다.
 * 분대가 내보낸 드론(Owner가 있는 드론)에서는 켜지지 않는다.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERENEMY_API UTerDroneStandaloneComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerDroneStandaloneComponent();

	/** 배치 위치를 순찰 중심으로 삼고 행동을 시작한다(드론 BeginPlay에서 부른다). */
	void StartStandalone();

	/** 드론 무리에 들어간다: 무리의 구역을 순찰하고, 발견·놓침·공격 순번·전투 자리를 무리가 정한다. */
	void JoinGroup(ATerDroneGroup* InGroup);
	/** 무리의 다른 드론이 대상을 발견했다. 바로 전투에 들어간다. */
	void Alert(AActor* NewTarget);
	/** 무리가 대상을 놓쳤다. 순찰로 돌아간다. */
	void StandDown();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// --------- 순찰 ---------
	/** 배치 위치를 중심으로 순찰할 수평 반경. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Patrol", meta=(Units="cm", ClampMin="0"))
	float PatrolRadius = 1000.0f;

	/** 순찰 지점의 높이 변화(배치 높이 기준 ±). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Patrol", meta=(Units="cm", ClampMin="0"))
	float PatrolHeightRange = 150.0f;

	/** 순찰 이동 속도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Patrol", meta=(Units="cm/s", ClampMin="1"))
	float PatrolSpeed = 300.0f;

	/** 순찰 지점에 도착한 뒤 머무는 시간(최소~최대). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Patrol", meta=(Units="s", ClampMin="0"))
	FVector2D PatrolWaitTime = FVector2D(1.0, 2.5);

	// --------- 감지 ---------
	/** 이 거리 안, 시야각 안에서 가려지지 않은 캐릭터를 발견한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Sight", meta=(Units="cm", ClampMin="0"))
	float SightRadius = 3000.0f;

	/** 기수 기준 좌우 시야 반각. 전투 중에는 시야각과 상관없이 보이면 계속 쫓는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Sight", meta=(Units="deg", ClampMin="0", ClampMax="180"))
	float SightHalfAngle = 70.0f;

	/** 전투 중 이 거리를 넘거나, LoseSightTime 동안 보이지 않으면 놓치고 순찰로 돌아간다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Sight", meta=(Units="cm", ClampMin="0"))
	float LoseSightRadius = 4500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Sight", meta=(Units="s", ClampMin="0"))
	float LoseSightTime = 4.0f;

	// --------- 전투 ---------
	/** 대상과 유지할 3D 거리(분대 대형 반경과 같은 의미). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Combat", meta=(Units="cm", ClampMin="100"))
	float EngageDistance = 1400.0f;

	/** 대상 기준 올려다보는 각도(높이). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Combat", meta=(Units="deg", ClampMin="0", ClampMax="80"))
	float EngageElevation = 18.0f;

	/** 발견 후 첫 기총소사까지. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Combat", meta=(Units="s", ClampMin="0"))
	float InitialAttackDelay = 2.0f;

	/** 기총소사가 끝나고(대기 비행으로 돌아온 뒤) 조준사격까지. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Combat", meta=(Units="s", ClampMin="0"))
	float StrafeToAimedDelay = 1.5f;

	/** 조준사격이 끝나고 다음 기총소사까지. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Standalone|Combat", meta=(Units="s", ClampMin="0"))
	float AimedToStrafeDelay = 2.5f;

private:
	friend class FTerDroneStandaloneTest;
	friend class FTerDroneGroupTest;
	enum class EAttack : uint8 { WaitStrafe, Strafing, WaitAimed, Aimed };

	ATerStrafeDrone* GetDrone() const;
	/** 대상이 보이는가(거리, 시야각, 가림). bRequireCone이 false면 시야각은 보지 않는다. */
	bool CanSee(const ATerStrafeDrone& Drone, const AActor& Candidate, bool bRequireCone) const;
	void UpdatePerception(ATerStrafeDrone& Drone);
	void TickPatrol(ATerStrafeDrone& Drone, float DeltaTime);
	void TickCombat(ATerStrafeDrone& Drone, AActor& TargetActor);
	void Engage(ATerStrafeDrone& Drone, AActor* NewTarget);
	void Disengage(ATerStrafeDrone& Drone);
	void PickPatrolPoint();

	/** 공격 순번을 무리에 돌려준다(무리가 없으면 아무것도 하지 않는다). */
	void ReleaseGroupAttack(const ATerStrafeDrone& Drone) const;

	TWeakObjectPtr<AActor> Target;
	TWeakObjectPtr<ATerDroneGroup> Group;
	FVector Home = FVector::ZeroVector;
	FVector PatrolGoal = FVector::ZeroVector;
	FVector PatrolCarrot = FVector::ZeroVector;
	float PatrolWaitUntil = 0.0f;
	float NextPerceptionTime = 0.0f;
	float LastSeenTime = 0.0f;
	float NextAttackTime = 0.0f;
	EAttack Attack = EAttack::WaitStrafe;
	bool bStarted = false;
};
