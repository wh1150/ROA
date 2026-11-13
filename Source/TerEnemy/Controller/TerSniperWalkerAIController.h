#pragma once

#include "CoreMinimal.h"
#include "TerWalkerAIController.h"
#include "TerSniperWalkerAIController.generated.h"

class ATerSniperRifleWalkerCharacter;

/**
 * Sniper Walker AI 컨트롤러. 시야 감지와 스쿼드를 쓰지 않고 거리만으로 플레이어를 감지한다.
 * 감지 중 미발견 상태에서는 0.1초마다 총구→조준 부위 사선을 확인해 보이면 TargetSpotted 를 보낸다.
 */
UCLASS()
class TERENEMY_API ATerSniperWalkerAIController : public ATerWalkerAIController {
	GENERATED_BODY()

public:
	ATerSniperWalkerAIController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	ATerSniperRifleWalkerCharacter* GetSniperEnemy() const;
	void ReleaseCombatTarget();

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void ClearCombatDelegates() override;

private:
	void UpdatePlayerSensing();
	ATerCharacter* FindPlayerInDetectRange() const;

	FTimerHandle SensingTimerHandle;
	double LastSensedTime = 0.0;
};
