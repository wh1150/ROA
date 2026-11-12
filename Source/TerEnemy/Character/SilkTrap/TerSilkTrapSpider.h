#pragma once

#include "CoreMinimal.h"
#include "Character/SilkTrap/TerSilkTrap.h"
#include "TerSilkTrapSpider.generated.h"

/**
 * 거미: 플레이어에게 기어가 근접 공격을 한다. 플레이어 공격에 맞으면 플레이어에게 뛰어들어 폭발한다.
 */
UCLASS()
class TERENEMY_API ATerSilkTrapSpider : public ATerSilkTrap
{
	GENERATED_BODY()

public:
	ATerSilkTrapSpider(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

protected:
	virtual void BeginPlay() override;
	virtual void TickTrap(float DeltaSeconds, APawn* Player) override;
	virtual bool HandleCombatHit(const FVector& HitDirection, AActor* Attacker) override;
	virtual void Landed(const FHitResult& Hit) override;

	/** 이 거리 안의 플레이어를 쫓는다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float AggroRadius = 1500.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float MoveSpeed = 500.0f;

	/** 이 거리 안이면 멈춰서 공격한다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float AttackRange = 160.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float AttackCooldown = 1.2f;

	/** 공격 애니메이션 길이 대비 판정 시점(0~1). 애니메이션에 노티파이가 없어서 비율로 정한다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0", ClampMax="1"))
	float AttackHitTimeRatio = 0.45f;

	/** 판정 구의 중심: 정면으로 이 거리. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float AttackReach = 110.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float AttackRadius = 80.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float MeleeDamage = 25.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float MeleePoiseDamage = 15.0f;

	/** 맞은 뒤 뛰어들기까지 예비 동작 시간. 플레이어가 피할 틈이다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float LeapWindup = 0.3f;

	/** 포물선 높이(0~1, 클수록 낮고 빠르게). SuggestProjectileVelocity_CustomArc의 ArcParam. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0.05", ClampMax="0.95"))
	float LeapArc = 0.6f;

	/** 뛰어드는 중 플레이어와 이 거리 안이면 폭발한다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float LeapExplodeDistance = 150.0f;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> MoveAnim;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TArray<TObjectPtr<UAnimSequence>> AttackAnims;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> LeapAnim;

private:
	void StartAttack();
	void AttackHitCheck();
	void EndAttack();
	void StartLeap();
	void Launch();

	bool bAttacking = false;
	bool bLeapLaunched = false;
	double NextAttackTime = 0.0;
	FTimerHandle AttackHitTimer;
	FTimerHandle AttackEndTimer;
	FTimerHandle LeapTimer;
};
