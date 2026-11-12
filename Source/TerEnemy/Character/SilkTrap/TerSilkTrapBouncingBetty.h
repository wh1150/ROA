#pragma once

#include "CoreMinimal.h"
#include "Character/SilkTrap/TerSilkTrap.h"
#include "TerSilkTrapBouncingBetty.generated.h"

class UCurveFloat;

/**
 * 바운싱 베티: 묻혀 있다가 좁은 범위에 플레이어가 들어오면 플레이어 키의 1.3배까지 튀어 오르고,
 * 떨어지면서 가슴·허리 높이에서 폭발한다. 공중에서 플레이어 공격에 맞으면 멀리 날아가 그곳에서 폭발한다.
 */
UCLASS()
class TERENEMY_API ATerSilkTrapBouncingBetty : public ATerSilkTrap
{
	GENERATED_BODY()

public:
	ATerSilkTrapBouncingBetty(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

protected:
	virtual void BeginPlay() override;
	virtual void TickTrap(float DeltaSeconds, APawn* Player) override;
	virtual bool HandleCombatHit(const FVector& HitDirection, AActor* Attacker) override;
	virtual void Landed(const FHitResult& Hit) override;

	/** 이 수평 거리 안에 플레이어가 들어오면 튀어 오른다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float TriggerRadius = 180.0f;

	/** 튀어 오르는 최고점: 플레이어 발 기준, 플레이어 키의 배수. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float PopHeightScale = 1.3f;

	/** 폭발 높이: 플레이어 중심(허리)에서 캡슐 반높이 비율만큼 위. 0=허리, 0.5=가슴 부근. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty")
	float ExplodeHeightRatio = 0.3f;

	/** 쳐냈을 때 날아가는 속도와 최대 거리. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float KnockSpeed = 2500.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float KnockDistance = 1500.0f;

	/** 쳐낸 방향에 더하는 상승 성분(0~1). */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0", ClampMax="1"))
	float KnockLift = 0.15f;

	/** 튀어 오르고 떨어지는 높이 커브. X=발동 후 시간(초), Y=정점 대비 높이 비율(0=시작 높이, 1=정점). 비우면 중력 포물선을 쓴다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|BouncingBetty")
	TObjectPtr<UCurveFloat> PopCurve;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> PopAnim;

	/** 튀어 오르는 애니메이션 재생 속도. 몸체가 위아래로 움직이는 타이밍을 실제 상승 속도에 맞춘다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation", meta=(ClampMin="0.05"))
	float PopPlayRate = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> AirLoopAnim;

private:
	void Pop(const APawn* Player);
	void TickKnocked(float DeltaSeconds);
	void TickPopCurve(float DeltaSeconds);

	float ExplodeZ = 0.0f;
	float PopStartZ = 0.0f;
	float PopRise = 0.0f;
	float PopElapsed = 0.0f;
	bool bKnocked = false;
	FVector KnockVelocity = FVector::ZeroVector;
	float KnockTravelled = 0.0f;
	FTimerHandle AirLoopTimer;
};
