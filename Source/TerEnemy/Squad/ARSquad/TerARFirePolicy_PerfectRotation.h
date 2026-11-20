#pragma once

#include "CoreMinimal.h"
#include "TerARFirePolicy.h"
#include "Engine/TimerHandle.h"
#include "TerARFirePolicy_PerfectRotation.generated.h"

// B) 원거리 스쿼드 인원 중 1명씩 돌아가며 필중 사격한다.
UCLASS(meta = (DisplayName = "B: Perfect Rotation"))
class TERENEMY_API UTerARFirePolicy_PerfectRotation : public UTerARFirePolicy
{
	GENERATED_BODY()
	
public:
	virtual void Initialize(UTerARSquadSubsystem* InSquad) override;
	virtual bool CanStartFire(const ATerAssaultRifleWalkerCharacter* Walker) const override;
	virtual void OnMemberJoined(ATerAssaultRifleWalkerCharacter* Walker) override;
	virtual void OnMemberLeft(ATerAssaultRifleWalkerCharacter* Walker) override;
	virtual void FillFireOrder(const ATerAssaultRifleWalkerCharacter* Walker, FTerARFireOrder& InOutOrder) override;
	virtual void OnFireFinished(ATerAssaultRifleWalkerCharacter* Walker, const FTerARFireResult& Result) override;

private:
	UPROPERTY() 
	TArray<TObjectPtr<ATerAssaultRifleWalkerCharacter>> AttackTokenOrder;
	
	void RotateAndScheduleWake(float Delay);
	void WakeFront();
	void OnAttackTimeOver();
	void ScheduleWake();
	
	FTimerHandle WakeHandle;
	FTimerHandle OnAttackTimeOverHandle;
	float MinRotationDelay = 1.f;
	float MaxRotationDelay = 3.f;
	float AttackTimeLimit = 5.f;
	double NextAttackAllowedTime = 0.f;
};
