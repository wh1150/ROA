#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerWalkerPatrolZone.generated.h"

class ATerCharacter;
class ATerWalkerCharacter;
class ATerEnemySpawner;
class UTerDropshipComponent;

USTRUCT(BlueprintType)
struct FTerWalkerPatrolSquad
{
	GENERATED_BODY()

	// 플레이어가 멀어 평시 이동을 멈춘 상태
	bool bSleeping = false;
	
	// 이 스쿼드에 속한 walker. 레벨에 배치된 walker를 지정한다. 게임 중에는 AddMember / RemoveMember 로 바뀐다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Patrol")
	TArray<TObjectPtr<ATerWalkerCharacter>> Members;

	// 이 스쿼드로 적을 보내는 스포너. 적이 전투 준비를 마칠 때마다(리셋 후 재스폰 포함) 스쿼드에 넣는다. walker 가 아닌 적은 넣지 않는다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Patrol")
	TArray<TObjectPtr<ATerEnemySpawner>> Spawners;
};

/**
 * 순찰 스쿼드를 가진 레벨 액터의 공통 부분.
 * 플레이어를 발견하기 전의 이동(순찰·배회)만 맡고, 전투 스쿼드(공격권, 사격 정책)와는 별개다.
 * 멤버 한 명이 플레이어를 발견하면 같은 스쿼드 전원이 인식하고, 전원이 인식 범위를 벗어나야 스쿼드 전체가 놓친다.
 * 저격·미니건처럼 평시 이동을 하지 않는 walker 는 받지 않는다.
 */
UCLASS(Abstract)
class TERENEMY_API ATerWalkerPatrolZone : public AActor
{
	GENERATED_BODY()

public:
	ATerWalkerPatrolZone();

	// 게임 중 walker 를 SquadIndex 스쿼드에 합류시킨다. 다른 순찰 스쿼드에 있으면 거기서 빠진다.
	UFUNCTION(BlueprintCallable, Category="Patrol")
	bool AddMember(ATerWalkerCharacter* Walker, int32 SquadIndex);

	// walker 를 스쿼드에서 뺀다. 빠진 walker 는 그 자리를 첫 지점으로 삼아 배회한다.
	UFUNCTION(BlueprintCallable, Category="Patrol")
	void RemoveMember(ATerWalkerCharacter* Walker);

	UFUNCTION(BlueprintPure, Category="Patrol")
	int32 GetSquadCount() const { return Squads.Num(); }

	int32 FindSquadIndex(const ATerWalkerCharacter* Walker) const;

	// 죽거나 사라진 멤버를 정리한다. 배회 재시작 없이 스쿼드에서만 뺀다.
	void HandleMemberGone(ATerWalkerCharacter* Walker);

	// 멤버가 플레이어를 발견했을 때. 같은 스쿼드 전원에게 인식시킨다.
	void NotifyMemberDetectedPlayer(ATerWalkerCharacter* Walker, ATerCharacter* Player);
	
	// Walker 말고 같은 스쿼드에서 Player 를 아직 인식 범위 안에 둔 멤버가 있는가
	bool IsSquadTrackingPlayer(const ATerWalkerCharacter* Walker, const ATerCharacter* Player) const;
	
	// 스쿼드 전체 놓침. 인식 중인 멤버를 모두 복귀시킨다.
	void NotifyMemberLostPlayer(ATerWalkerCharacter* Walker);

	// 평시 이동을 이 액터가 직접 지휘하는가(스플라인). false 면 walker 가 아래 영역 안에서 각자 배회한다.
	virtual bool DrivesMemberMovement() const { return false; }
	virtual bool IsInWanderArea(const FVector& Location) const { return true; }
	virtual bool PickWanderPoint(FVector& OutLocation) const { return false; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 스쿼드 구성원이 바뀐 직후
	virtual void OnSquadMembersChanged(int32 SquadIndex) {}

	// 스쿼드 멤버 중 플레이어를 인식 중인 개체가 있으면 그 플레이어
	ATerCharacter* GetSquadTarget(int32 SquadIndex) const;
	static bool IsMemberAlive(const ATerWalkerCharacter* Walker);

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Patrol")
	TArray<FTerWalkerPatrolSquad> Squads;

	// TerEnemy -> TerGame 모듈 의존 방향을 유지하기 위해 드랍쉽 연결은 Zone에서 처리한다. 투하된 워커는 자동 생성한 전용 스쿼드에 모은다.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Patrol")
	TArray<TObjectPtr<AActor>> Dropships;

	// 스쿼드 전원이 플레이어에게서 이 거리보다 멀면 평시 이동을 멈춘다. 0 이면 쓰지 않는다.
	// 시야(1500)·놓침(1800)·소리 인식(1000) 거리보다 충분히 커야 한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patrol|Optimization", meta=(Units="cm", ClampMin="0.0"))
	float SleepDistance = 6000.f;

	// 멈춘 스쿼드를 다시 움직이는 거리. SleepDistance 보다 작게 두어 경계에서 켜졌다 꺼지지 않게 한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patrol|Optimization", meta=(Units="cm", ClampMin="0.0"))
	float WakeDistance = 5000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patrol|Optimization", meta=(Units="s", ClampMin="0.1"))
	float SleepCheckInterval = 0.5f;

	bool IsSquadSleeping(int32 SquadIndex) const { return Squads.IsValidIndex(SquadIndex) && Squads[SquadIndex].bSleeping; }
	// 잠듦/깸 직후. 스플라인이 지휘 상태를 정리한다.
	virtual void OnSquadSleepChanged(int32 SquadIndex, bool bSleeping) {}
	
private:
	bool RegisterMember(ATerWalkerCharacter* Walker, int32 SquadIndex);
	void RemoveMemberInternal(ATerWalkerCharacter* Walker, bool bRestartIdleMovement);
	static void RestartIdleMovement(ATerWalkerCharacter* Walker);
	void HandleSpawnerStateChanged(ATerEnemySpawner* Spawner);
	void HandleCargoDropped(UTerDropshipComponent* Dropship);
	void UpdateSquadSleep();
	void SetSquadSleeping(int32 SquadIndex, bool bSleeping);
	// 스쿼드 전파 인식을 한 프레임에 한 명씩 나눈다. 여러 멤버의 전투 시작(위치 탐색·경로탐색)이 한 프레임에 몰리지 않게 한다.
	void ProcessPendingDetection();

	TArray<TPair<TWeakObjectPtr<ATerWalkerCharacter>, TWeakObjectPtr<ATerCharacter>>> PendingDetections;
	FTimerHandle PendingDetectionTimerHandle;
	FTimerHandle SleepCheckTimerHandle;
	int32 DropshipSquadIndex = INDEX_NONE;
	bool bPropagatingDetection = false;
};
