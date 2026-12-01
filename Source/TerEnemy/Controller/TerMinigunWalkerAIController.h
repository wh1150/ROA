#pragma once

#include "CoreMinimal.h"
#include "TerWalkerAIController.h"
#include "TerMinigunWalkerAIController.generated.h"

class ATerMinigunWalkerCharacter;

/**
 * Minigun Walker AI 컨트롤러. 시야 감지 25m, 스쿼드 없음.
 * 미발견: 배치 위치 주변 무작위 순찰. 발견: 총을 든 뒤 사격 위치(사격 거리 안 + 총구에서 보임)까지 접근 → 사격(GA, FireDuration) →
 * 플레이어 기준 옆으로 몇 m 이동(총을 든 채 플레이어를 보며 걸음) → 다시 사격. 사격 중에는 움직이지 않는다.
 */
UCLASS()
class TERENEMY_API ATerMinigunWalkerAIController : public ATerWalkerAIController {
	GENERATED_BODY()

public:
	ATerMinigunWalkerAIController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	ATerMinigunWalkerCharacter* GetMinigunEnemy() const;
	virtual void CancelCombatMovement() override;
	// 인식 중: 걸을 때는 몸이 플레이어를 향하고(초점 회전), 서 있을 때는 상체(조준 AO)만 돌다가 한계에서 하체 Turn 몽타주.
	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override;

	// --------- 순찰(미발견) ---------
	void StartPatrol();
	void StopPatrol();

	// --------- 사격 위치 잡기 ---------
	// 지금 자리에서 쏠 수 있으면 바로 true. 아니면 플레이어 쪽으로 이동하며 0.1초마다 확인한다.
	void StartMoveToFirePosition();
	void StopMoveToFirePosition();
	bool IsFirePositionReached() const { return bFirePositionReached; }

	// --------- 옆 이동(사격 뒤) ---------
	// 플레이어를 중심으로 현재 거리를 유지한 채 MinDistance~MaxDistance 만큼 옆으로 간다. 갈 곳이 없으면 제자리.
	void StartReposition(float MinDistance, float MaxDistance);
	void StopReposition();
	bool IsRepositioning() const { return RepositionRequestID.IsValid(); }

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void HandleCombatMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

	// 시야 감지 거리
	UPROPERTY(EditDefaultsOnly, Category = "AI|Minigun", meta = (Units = "cm", ClampMin = "0.0"))
	float DetectRadius = 2500.f;

	UPROPERTY(EditDefaultsOnly, Category = "AI|Minigun", meta = (Units = "cm", ClampMin = "0.0"))
	float LoseDetectRadius = 2800.f;

	// 사격 위치를 잡는 중 플레이어가 이 거리 밖이면 놓치고 복귀한다.
	UPROPERTY(EditDefaultsOnly, Category = "AI|Minigun", meta = (Units = "cm", ClampMin = "0.0"))
	float LoseTargetDistance = 3500.f;

	// 순찰 반경(배치 위치 기준). 0 이면 순찰하지 않는다.
	UPROPERTY(EditDefaultsOnly, Category = "AI|Minigun|Patrol", meta = (Units = "cm", ClampMin = "0.0"))
	float PatrolRadius = 800.f;

	// 순찰 지점 사이 최소 거리
	UPROPERTY(EditDefaultsOnly, Category = "AI|Minigun|Patrol", meta = (Units = "cm", ClampMin = "0.0"))
	float PatrolMinStep = 300.f;

	UPROPERTY(EditDefaultsOnly, Category = "AI|Minigun|Patrol", meta = (Units = "s", ClampMin = "0.0"))
	float PatrolWaitMin = 2.f;

	UPROPERTY(EditDefaultsOnly, Category = "AI|Minigun|Patrol", meta = (Units = "s", ClampMin = "0.0"))
	float PatrolWaitMax = 4.f;

private:
	void RequestPatrolMove();
	void CheckFirePosition();
	bool CanFireFromHere() const;
	bool StartApproachMove();
	void SetMoveFacing(bool bFacePlayer, float Speed);
	bool RequestOrbitMove(float MinDistance, float MaxDistance);

	FTimerHandle PatrolWaitTimerHandle;
	FTimerHandle FirePositionTimerHandle;
	FTimerHandle RepositionTimeoutHandle;
	FAIRequestID PatrolRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID ApproachRequestID = FAIRequestID::InvalidRequest;
	FAIRequestID RepositionRequestID = FAIRequestID::InvalidRequest;
	double NextApproachRequestTime = 0.0;
	double NextStrafeRequestTime = 0.0;
	double StrafeSide = 1.0;
	bool bPatrolling = false;
	bool bFirePositionReached = false;
	// 걷는 동안 몸이 플레이어를 향할지(접근·옆 이동). 서 있으면 몸은 돌지 않는다.
	bool bFacePlayerWhileMoving = false;
	// 걷기 시작 후 몸 회전 속도 올림 정도(0~1)
	float MoveTurnBlend = 0.f;
};
