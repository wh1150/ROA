#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerDroneGroup.generated.h"

class ATerStrafeDrone;
class USphereComponent;

/**
 * 레벨에 배치하는 드론 무리. 시작하면 순찰 구역 안에 드론을 소환해 한 그룹으로 묶는다.
 * 드론들은 구역 안을 각자 순찰하다가, 한 대라도 캐릭터를 보면 그룹 전체가 모여들어 전투에 들어간다.
 * 전투 중에는 대상 둘레로 자리를 나누고, 동시에 공격하는 수를 제한한다. 아무도 못 본 채 시간이 지나면 다 같이 순찰로 돌아간다.
 */
UCLASS()
class TERENEMY_API ATerDroneGroup : public AActor
{
	GENERATED_BODY()

public:
	ATerDroneGroup();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	/** 소환할 드론 BP. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone Group")
	TSubclassOf<ATerStrafeDrone> DroneClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone Group", meta=(ClampMin="1", ClampMax="12"))
	int32 DroneCount = 3;

	/** 이 액터를 중심으로 순찰할 수평 반경(뷰포트에 구로 보인다). 처음 소환도 이 안에서 한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone Group|Patrol", meta=(Units="cm", ClampMin="0"))
	float PatrolRadius = 1500.0f;

	/** 순찰 높이 변화(이 액터 높이 기준 ±). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone Group|Patrol", meta=(Units="cm", ClampMin="0"))
	float PatrolHeightRange = 150.0f;

	/** 아무도 대상을 보지 못한 채 이 시간이 지나면 그룹 전체가 순찰로 돌아간다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone Group|Combat", meta=(Units="s", ClampMin="0"))
	float LoseSightTime = 5.0f;

	/** 동시에 기총소사·조준사격을 하는 드론 수. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone Group|Combat", meta=(ClampMin="1"))
	int32 MaxSimultaneousAttacks = 2;

	/** 그룹 안에서 공격이 시작되는 최소 간격(한꺼번에 몰리지 않게). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone Group|Combat", meta=(Units="s", ClampMin="0"))
	float MinAttackGap = 0.8f;

	/** 전투 중 대상 둘레에 드론끼리 벌리는 각도. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Drone Group|Combat", meta=(Units="deg", ClampMin="0", ClampMax="90"))
	float SlotSpacing = 28.0f;

	// --------- 그룹 드론이 쓰는 질의 ---------
	FVector GetPatrolCenter() const { return GetActorLocation(); }
	AActor* GetTarget() const { return Target.Get(); }
	/** 그룹 드론이 대상을 봤다. 처음이면 그룹 전체가 전투에 들어간다. */
	void ReportSighting(AActor* Seen);
	/** 공격을 시작해도 되는가. true면 공격 수를 차지하고, 끝나면 ReleaseAttack으로 돌려준다. */
	bool TryAcquireAttack(const ATerStrafeDrone* Drone);
	void ReleaseAttack(const ATerStrafeDrone* Drone);
	/** 대상 둘레에서 이 드론이 설 수평 방향(대상 → 드론). */
	FVector GetSlotDirection(const ATerStrafeDrone* Drone) const;

protected:
	virtual void BeginPlay() override;

private:
	friend class FTerDroneGroupTest;
	void SpawnDrones();
	void AddMember(ATerStrafeDrone* Drone);
	void Disengage();
	/** 살아 있는(전투에 참여할 수 있는) 그룹 드론. */
	void GetActiveMembers(TArray<ATerStrafeDrone*, TInlineAllocator<12>>& Out) const;

	UPROPERTY(VisibleAnywhere, Category="Drone Group")
	TObjectPtr<USceneComponent> SceneRoot;

	/** 순찰 구역 표시(에디터 전용, 충돌 없음). */
	UPROPERTY(VisibleAnywhere, Category="Drone Group")
	TObjectPtr<USphereComponent> PatrolArea;

	TArray<TWeakObjectPtr<ATerStrafeDrone>> Members;
	TArray<TWeakObjectPtr<const ATerStrafeDrone>> Attackers;
	TWeakObjectPtr<AActor> Target;
	float LastSeenTime = 0.0f;
	float LastAttackTime = -100.0f;
};
