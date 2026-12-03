#pragma once

#include "CoreMinimal.h"
#include "Character/SilkTrap/TerSilkTrap.h"
#include "TerSilkTrapSpider.generated.h"

class UTerSilkTrapAttackGroup;
class ATerMuleCarrier;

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
	/** Pairwise movement overlap with MULEs, with soft foot avoidance when requesting a path. */
	void AddMuleToAvoid(ATerMuleCarrier* Mule);
	/** 지금 Target을 공격하기 시작할 수 있는지(사거리 안, 쿨타임 끝, 다른 행동 중 아님). */
	bool CanJoinGroupAttack(const APawn* Target) const;
	/**
	 * 대상을 감싸며 다가갈 다음 목표점. 지금 방위에서 맡은 방위(SlotAngle, 라디안) 쪽으로 최대 ArcStepDegrees만 돌고,
	 * 거리는 Radius 안이면 Radius, 밖이면 지금 거리의 85%(Radius 이상)로 좁힌다.
	 */
	static FVector ComputeSurroundGoal(const FVector& From, const FVector& TargetLocation, float SlotAngle, float Radius, float ArcStepDegrees);
	void HoldInCarrierArmor();
	void UnfoldFromSidePort(float FlightSeconds);
	/** 모체에서 기어 나온다. 경로를 따라가는 동안에는 공격하거나 피해를 받지 않는다. */
	void CrawlDownCarrier(const TArray<FVector>& Path, float Speed, float AttackDelay = 0.0f);
	void FinishCarrierCrawl();
	bool IsCrawlingDownCarrier() const { return bCrawling; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickTrap(float DeltaSeconds, APawn* Player) override;
	virtual bool HandleCombatHit(const FVector& HitDirection, AActor* Attacker) override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;

	/** 이 거리 안의 플레이어를 쫓는다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float AggroRadius = 1500.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float MoveSpeed = 500.0f;

	/** 곧장 달려들지 않고 네브메시 경로로 대상 주변을 감싸듯 다가간다(같은 무리끼리 둘레를 나눠 맡는다). 네브메시가 없으면 곧장 다가간다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider|Surround")
	bool bSurroundTarget = true;

	/** 둘러설 때 대상과의 거리(공격 사거리 안). */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider|Surround", meta=(ClampMin="0", Units="cm"))
	float SurroundRadius = 170.0f;

	/** 다가가며 한 번에 돌아 들어가는 최대 각도. 작을수록 크게 돌아서 온다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider|Surround", meta=(ClampMin="5", ClampMax="180", Units="deg"))
	float SurroundArcStep = 60.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider|Surround", meta=(ClampMin="0.05", Units="s"))
	float SurroundRepathInterval = 0.3f;

	/** 이 거리 안이면 멈춰서 공격한다. 여럿이 몰려 서로 막혀도 뒷줄(대상에서 약 145~180cm)이 닿도록 잡는다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float AttackRange = 220.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float AttackCooldown = 1.2f;

	/** 공격 애니메이션 길이 대비 판정 시점(0~1). 애니메이션에 노티파이가 없어서 비율로 정한다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0", ClampMax="1"))
	float AttackHitTimeRatio = 0.45f;

	/** 판정 구의 중심: 정면으로 이 거리. 반지름과 합쳐 약 45~235cm를 덮어 AttackRange 끝과 바짝 붙은 대상 모두 맞는다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float AttackReach = 140.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float AttackRadius = 95.0f;

	/** 플레이어에게 실드가 남아 있을 때의 근접 공격 데미지. 실드가 데미지의 70%를 받고 HP는 30%(약 3)를 받는다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float MeleeDamage = 10.0f;

	/** 플레이어 실드가 깨져 있을 때의 근접 공격 데미지. 전부 HP로 받는다: 10 → HP -10. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float MeleeNoShieldDamage = 10.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0"))
	float MeleePoiseDamage = 15.0f;

	/** 이만큼 맞으면 넘어져 터진다. 그 전의 피격은 뒤로 밀리기만 한다. 실크트랩(베티 등)의 폭발은 한 번에 터뜨린다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="1"))
	int32 HitsToKill = 2;

	/** 죽지 않는 피격(공격·패링)에 맞은 방향으로 미끄러지는 거리(뒤집힌 오류 베티가 밀리는 700cm의 3/8). */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0", Units="cm"))
	float HitSlideDistance = 262.5f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0.01", Units="s"))
	float HitSlideDuration = 0.25f;

	/** 밀린 뒤 제자리에서 중심을 잡는 시간. 끝나야 다시 다가온다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Spider", meta=(ClampMin="0", Units="s"))
	float HitRecoverTime = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> MoveAnim;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TArray<TObjectPtr<UAnimSequence>> AttackAnims;

private:
	void StartAttack();
	void AttackHitCheck();
	void EndAttack();
	void UpdateCrawl(float DeltaSeconds);
	void UpdateStagger(float DeltaSeconds);
	float GetSurroundAngle(const APawn* Target) const;
	/** 네브메시 경로로 Goal을 향한다. AI·네브메시가 없거나 경로를 못 구하면 false(곧장 다가가는 이동으로 대신한다). */
	bool MoveTowardsSurround(const APawn* Target, const FVector& Goal);
	FVector GetMuleFootAvoidanceGoal(const FVector& Goal, const FVector& TargetLocation) const;
	void StopNavMove();

	bool bAttacking = false;
	bool bCrawling = false;
	double NextSurroundRepathTime = 0.0;
	bool bSurroundNavFailed = false;
	FVector SurroundNavGoal = FVector::ZeroVector;
	TArray<TWeakObjectPtr<ATerMuleCarrier>> MulesToAvoid;
	TArray<FVector> CrawlPath;
	int32 CrawlIndex = 0;
	float CrawlSpeed = 250.0f;
	float CrawlAttackDelay = 0.0f;
	bool bMountedInArmor = false;
	float ArmorUnfoldRemaining = 0.0f;
	/** 피격 후 넘어져 터질 때까지 기다리는 중. */
	bool bDying = false;
	/** 죽지 않는 피격으로 밀렸다가 중심을 잡는 중. */
	bool bStaggered = false;
	int32 HitsTaken = 0;
	float StaggerElapsed = 0.0f;
	float StaggerProgress = 0.0f;
	FVector StaggerDirection = FVector::ZeroVector;
	/** 지금 처리 중인 피격이 실크트랩 폭발이다. */
	bool bLethalHit = false;
	double NextAttackTime = 0.0;
	FTimerHandle KnockTimer;
	FTimerHandle AttackHitTimer;
	FTimerHandle AttackEndTimer;
	// 모체가 먼저 사라져도 남은 거미들은 같은 공격권을 유지한다.
	UPROPERTY(Transient) TObjectPtr<UTerSilkTrapAttackGroup> AttackGroup;
};
