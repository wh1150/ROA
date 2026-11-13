#pragma once

#include "CoreMinimal.h"
#include "Character/SilkTrap/TerSilkTrap.h"
#include "TerSilkTrapBouncingBetty.generated.h"

class UCurveFloat;
class UMaterialInterface;

/**
 * 바운싱 베티: 묻혀 있다가 좁은 범위에 플레이어가 들어오면 플레이어 키의 1.3배까지 튀어 오르고,
 * 떨어지면서 가슴·허리 높이에서 폭발한다. 공중에서 플레이어 공격에 맞으면 맞은 방향으로 포물선을 그리며 날아가
 * 바닥에 떨어진 뒤 잠시 후 폭발한다.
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
	virtual float GetPlayerExplosionDamage(const AActor* Victim) const override;

	/** 이 수평 거리 안에 플레이어가 들어오면 튀어 오른다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float TriggerRadius = 180.0f;

	/** 튀어 오르는 최고점: 플레이어 발 기준, 플레이어 키의 배수. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float PopHeightScale = 1.3f;

	/** 폭발 높이: 플레이어 중심(허리)에서 캡슐 반높이 비율만큼 위. 0=허리, 0.5=가슴 부근. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty")
	float ExplodeHeightRatio = 0.3f;

	/**
	 * 폭발에 맞은 플레이어의 실드 상태별 데미지. 플레이어는 실드가 남아 있으면 데미지의 70%를 실드, 30%를 HP로 받고
	 * 실드가 없으면 전부 HP로 받는다(TerPlayerDamageReceiverComponent의 UnguardedArmorDamageRatio 0.7 기준).
	 * HP 감소가 소수점 한 자리로 떨어지도록 값을 정했다.
	 * 실드 가득(50): 71.6667 → 실드 몫 50.17로 전부 깨짐, HP -21.5
	 * (HP를 -21.4로 맞추면 실드 몫이 49.93이라 실드가 조금 남는다)
	 */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float FullShieldExplosionDamage = 71.6667f;

	/** 실드 일부 남음: 133.3333 → 실드 전부 깨짐, HP -40 */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float PartialShieldExplosionDamage = 133.3333f;

	/** 실드 깨짐(0): 60 → HP -60 */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float NoShieldExplosionDamage = 60.0f;

	/** 쳐냈을 때 떨어지는 지점: 때린 캐릭터로부터 폭발 반경(ExplosionRadius)의 이 배수만큼 떨어진 곳. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float KnockDistanceScale = 1.8f;

	/** 쳐냈을 때 포물선 모양(0~1, 클수록 낮고 빠르게). SuggestProjectileVelocity_CustomArc의 ArcParam. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0.05", ClampMax="0.95"))
	float KnockArc = 0.5f;

	/** 쳐냈을 때 중력 배수. 클수록 같은 지점에 더 빠르고 묵직하게 떨어진다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0.1"))
	float KnockGravityScale = 1.69f;

	/** 쳐내진 뒤 바닥에 떨어지면 몸체에 덧씌워 폭발까지 점점 달아오르게 하는 오버레이 머티리얼(M_SilkTrap_HeatOverlay). */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|BouncingBetty")
	TObjectPtr<UMaterialInterface> HeatOverlayMaterial;

	/** 쳐내진 뒤 바닥에서 터질 때 쓰는 작은 폭발 이펙트. 비우면 ExplosionFX를 쓴다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|BouncingBetty")
	TObjectPtr<UNiagaraSystem> KnockExplosionFX;

	/** 쳐내진 뒤 바닥에 떨어지고 나서 폭발까지의 시간. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|BouncingBetty", meta=(ClampMin="0"))
	float KnockFuseTime = 0.5f;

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

	/** 쳐내졌을 때 재생하는 애니메이션(Anim_RecieveDamage_FallBack). */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> KnockAnim;

	/** KnockAnim에서 몸통이 뒤집혀 바닥에 닿는 시점(초). 이 시점이 착지와 맞도록 재생 속도를 정한다. KnockAnim에 맞춘 값이다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation", meta=(ClampMin="0.01"))
	float KnockAnimLandTime = 0.33f;

	/** KnockAnim에서 몸통이 뒤로 굴러가는 거리. 보이는 몸통이 목표 지점에 떨어지도록 그만큼 덜 날린다. KnockAnim에 맞춘 값이다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation", meta=(ClampMin="0"))
	float KnockAnimTravel = 146.0f;

private:
	void Pop(const APawn* Player);
	void TickPopCurve(float DeltaSeconds);

	float ExplodeZ = 0.0f;
	float PopStartZ = 0.0f;
	float PopRise = 0.0f;
	float PopElapsed = 0.0f;
	bool bKnocked = false;
	FTimerHandle AirLoopTimer;
	FTimerHandle KnockFuseTimer;
};
