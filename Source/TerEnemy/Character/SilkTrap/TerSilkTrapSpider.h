#pragma once

#include "CoreMinimal.h"
#include "Character/SilkTrap/TerSilkTrap.h"
#include "TerSilkTrapSpider.generated.h"

class UTerSilkTrapAttackGroup;

/**
 * 거미: 플레이어에게 기어가 근접 공격을 한다. 플레이어 공격에 맞으면 스파이더마인처럼 그 자리에서 뒤로 넘어져
 * 달아오르다가 주변 적에게만 피해를 주며 터진다. 패링 반격도 같은 피격 폭발을 사용한다.
 * 공격 애니메이션마다 판정 시점이 달라도 판정 전까지 재생 속도를 늦춰 가장 느린 공격과 같은 시점에 판정한다.
 */
UCLASS()
class TERENEMY_API ATerSilkTrapSpider : public ATerSilkTrap
{
	GENERATED_BODY()
	friend class FTerMuleCarrierTest;

public:
	ATerSilkTrapSpider(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	void SetAttackGroup(UTerSilkTrapAttackGroup* InGroup);
	void HoldInCarrierArmor();
	/** 모체에서 기어 나온다. 경로를 따라가는 동안에는 공격하거나 피해를 받지 않는다. */
	void CrawlDownCarrier(const TArray<FVector>& Path, float Speed, float AttackDelay = 0.0f);
	void FinishCarrierCrawl();
	bool IsCrawlingDownCarrier() const { return bCrawling; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickTrap(float DeltaSeconds, APawn* Player) override;
	virtual bool HandleCombatHit(const FVector& HitDirection, AActor* Attacker) override;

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

	/**
	 * 플레이어에게 실드가 남아 있을 때의 근접 공격 데미지. 실드가 데미지의 70%를 받고 HP는 30%를 받는다: 23.333332 → HP -7.
	 * (HP 몫 = 데미지 × (1 - 0.7)이 float로 정확히 7이 되는 값이다. 23.3333이면 6.99999가 된다.)
	 */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float MeleeDamage = 23.333332f;

	/** 플레이어 실드가 깨져 있을 때의 근접 공격 데미지. 전부 HP로 받는다: 25 → HP -25. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float MeleeNoShieldDamage = 25.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float MeleePoiseDamage = 15.0f;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> MoveAnim;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TArray<TObjectPtr<UAnimSequence>> AttackAnims;

private:
	void StartAttack();
	void AttackHitCheck();
	void EndAttack();
	void UpdateCrawl(float DeltaSeconds);

	bool bAttacking = false;
	bool bCrawling = false;
	TArray<FVector> CrawlPath;
	int32 CrawlIndex = 0;
	float CrawlSpeed = 250.0f;
	float CrawlAttackDelay = 0.0f;
	bool bMountedInArmor = false;
	float ArmorUnfoldRemaining = 0.0f;
	/** 피격 후 넘어져 터질 때까지 기다리는 중. */
	bool bDying = false;
	double NextAttackTime = 0.0;
	FTimerHandle KnockTimer;
	FTimerHandle AttackHitTimer;
	FTimerHandle AttackEndTimer;
	// 모체가 먼저 사라져도 남은 거미들은 같은 공격권을 유지한다.
	UPROPERTY(Transient) TObjectPtr<UTerSilkTrapAttackGroup> AttackGroup;
};
