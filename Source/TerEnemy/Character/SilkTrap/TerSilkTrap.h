#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "Combat/Damage/TerDamageable.h"
#include "TerSilkTrap.generated.h"

class UAbilitySystemComponent;
class UAIHurtboxComponent;
class UAnimSequence;
class UMaterialInterface;
class UNiagaraSystem;
class USoundBase;
class UTerSoundCatalogComponent;

UENUM(BlueprintType)
enum class ETerSilkTrapState : uint8
{
	Buried,
	Unburrowing,
	Active,
	Airborne,
	Dead
};

/**
 * 실크트랩(지뢰형 거미 로봇) 공통 베이스. HP 없이 한 번 맞으면 반응하는 일회성 적이다.
 * 애니메이션은 ABP 없이 메시 단일 노드 재생으로 상태별 시퀀스를 직접 튼다.
 */
UCLASS(Abstract)
class TERENEMY_API ATerSilkTrap : public ACharacter, public IAbilitySystemInterface, public ITerDamageable
{
	GENERATED_BODY()
	friend class FTerMuleCarrierTest;

public:
	ATerSilkTrap(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;

	UFUNCTION(BlueprintPure, Category="SilkTrap")
	ETerSilkTrapState GetTrapState() const { return State; }

	/** Detonates in place without damaging anyone (cheat command and the carrier's power-down death). */
	void DetonateForCheat() { Explode(false, false); }
	/**
	 * 모체가 착지하며 밟았다: 적은 해치지 않는다. bDamagePlayer면 플레이어를 퍼펙트 패링으로만 막히는(가드 넉백 단계) 폭발로 맞힌다.
	 */
	void DetonateUnderCarrier(const bool bDamagePlayer) { bCrushedByCarrier = true; Explode(bDamagePlayer, false); }
	/** 모체가 살포한 지뢰: 폭발 피해 범위와 폭발 이펙트 크기를 Scale배로 키운다. */
	virtual void ApplyCarrierScale(float Scale);
	/** 모체가 착지할 때 쓰는 캐릭터 감지 범위(수평). 네 발이 그리는 사각형에 이 범위가 닿으면 밟힌다. 0이면 사각형 안에 있어야 한다. */
	virtual float GetCarrierCrushRadius() const { return 0.0f; }

	/** 모체에서 사출되는 동안 AI/기폭을 멈추고 포물선을 따라 착지한 뒤 원래 행동을 시작한다. */
	void LaunchFromCarrier(const FVector& LandingLocation, float Duration, float ArcHeight, bool bFoldAndSpin = false);
	bool IsDeployingFromCarrier() const { return bDeployingFromCarrier; }
	/** 모체가 쏜 지뢰가 떨어질 지점(비행 중일 때 유효). */
	FVector GetDeploymentEnd() const { return DeploymentEnd; }
	/**
	 * LaunchFromCarrier 직후: 사출구에 걸려 튕긴 것처럼 첫 프레임부터 진행 방향으로 앞이 들리며 세로로 구르고,
	 * 예정 착지 시각에 정확히 뒤집힌 자세(PrepareTumblePose)로 끝난다. SteadySpeed는 튕김(Kick, KickTime) 뒤 정속(deg/s).
	 * 포물선 높이·비행 시간은 ArcScale·DurationScale배.
	 */
	void SetTumbleFlight(float SteadySpeed, float Kick, float KickTime, float ArcScale, float DurationScale);
	bool IsTumbling() const { return bDeployingFromCarrier && bDeploymentTumble; }
	/** 사출 후 Time초의 텀블 각도(정속 SteadySpeed, 첫 프레임 각속도 SteadySpeed×(1+Kick), 시간 상수 KickTime). */
	static float TumbleRawAngle(float Time, float SteadySpeed, float Kick, float KickTime);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Landed(const FHitResult& Hit) override;

	/** 죽지 않은 동안 매 틱(매장 중에는 BuriedTickInterval 간격) 호출된다. Player는 없을 수 있다. */
	virtual void TickTrap(float DeltaSeconds, APawn* Player) {}
	/** 플레이어 공격에 맞았을 때. HitDirection은 공격자에서 지뢰 쪽 수평 방향. 처리했으면 true. */
	virtual bool HandleCombatHit(const FVector& HitDirection, AActor* Attacker) { return false; }

	/** 폭발이 플레이어에게 주는 데미지. 맞는 플레이어의 실드 상태(가득/일부/없음)에 따라 정한다. */
	float GetPlayerExplosionDamage(const AActor* Victim) const;

	/** 플레이어의 현재 실드(RegenerativeArmor). 실드 속성이 없으면 -1. OutMaxShield에 최대치를 돌려준다. */
	float GetPlayerShield(const AActor* Victim, float* OutMaxShield = nullptr) const;

	/** 피격 후 달아올라 주변 적에게만 피해를 주는 작은 폭발로 사라진다. 이미 시작했으면 무시한다. */
	void StartKnockFuse();
	virtual float GetKnockFuseTime() const { return KnockFuseTime; }
	virtual float GetKnockHeatDuration() const { return GetKnockFuseTime(); }
	/** 텀블 사출이 끝날 뒤집힌 자세: 메시 상대 변환과 회전 중심(액터 공간). 준비하지 못하면 false(텀블하지 않는다). */
	virtual bool PrepareTumblePose(FTransform& OutFinalMesh, FVector& OutPivot) { return false; }
	/** 텀블 사출 착지. 메시는 이미 뒤집힌 자세다. */
	virtual void LandTumbled() { EnterBuried(); }
	void StartKnockHeat(float Duration);
	void ClearKnockFuse();

	void SetState(ETerSilkTrapState NewState);
	/** 바닥에 묻힌 상태: 이동을 멈추고 감지만 느린 틱으로 돈다. */
	void EnterBuried();
	virtual bool CanBeHitWhileBuried() const { return false; }
	/** 묻힌 상태에서 깨어난다: 피격 판정과 매 틱 갱신을 켠다. */
	void LeaveBuried(ETerSilkTrapState NewState);
	void SetHurtboxEnabled(bool bEnabled);
	void SetBlocksCharacters(bool bBlock);

	void PlayAnim(UAnimSequence* Anim, bool bLoop, float PlayRate = 1.0f);
	APawn* GetTargetPlayer() const;
	/** 캡슐 전체 높이. 캡슐이 없으면 180. */
	static float GetCharacterHeight(const APawn* Pawn);
	void FaceTowards(const FVector& Location, float DeltaSeconds, float InterpSpeed);

	/** 폭발하고 사라진다. 다른 실크트랩은 절대 맞히지 않는다(연쇄 없음). AtLocation이 없으면 액터 위치에서 터진다. FXOverride가 있으면 ExplosionFX 대신 쓴다. */
	void Explode(bool bDamagePlayer, bool bDamageEnemies, const FVector* AtLocation = nullptr, UNiagaraSystem* FXOverride = nullptr);
	/** 폭발 없이 쓰러진다. */
	void Kill();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="SilkTrap")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="SilkTrap")
	TObjectPtr<UAIHurtboxComponent> Hurtbox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="SilkTrap")
	TObjectPtr<UTerSoundCatalogComponent> SoundCatalogComponent;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> IdleAnim;

	/** 묻혀 있는 자세. 마지막 프레임을 유지한다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> BuriedAnim;
	/** 사출 중 원반 형태로 접은 자세. 마지막 프레임을 유지한다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation") TObjectPtr<UAnimSequence> FlightFoldAnim;
	UPROPERTY(EditAnywhere, Category="SilkTrap|Animation", meta=(Units="deg/s")) float FlightSpinSpeed = 720.0f;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> DeathAnim;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Explosion")
	TObjectPtr<UNiagaraSystem> ExplosionFX;

	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Explosion")
	TObjectPtr<USoundBase> ExplosionSound;

	UFUNCTION(NetMulticast, Reliable)
	void MulticastExplosionFX(UNiagaraSystem* System, FVector_NetQuantize10 Location, float Scale);
	bool bPresentedExplosion = false;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion", meta=(ClampMin="0"))
	float ExplosionRadius = 250.0f;
	/** Small counter-explosion; player-targeting explosions keep their existing radius. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion", meta=(ClampMin="0"))
	float ReflectedExplosionRadius = 90.0f;
	/** 폭발 이펙트 크기 배수(모체가 살포한 지뢰는 ApplyCarrierScale로 키운다). */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion", meta=(ClampMin="0"))
	float ExplosionFXScale = 1.0f;

	/**
	 * 폭발에 맞은 플레이어의 실드 상태별 데미지. 플레이어는 실드가 남아 있으면 데미지의 70%를 실드, 30%를 HP로 받고
	 * 실드가 없으면 전부 HP로 받는다(TerPlayerDamageReceiverComponent의 UnguardedArmorDamageRatio 0.7 기준).
	 * HP 감소가 자연수로 떨어지도록 값을 정했다. 플레이어가 HP 몫을 데미지 × (1 - 0.7)로 float 계산하므로
	 * 그 곱이 float로 정확히 정수가 되는 값을 쓴다(예: 73.3333은 HP -21.99999가 된다).
	 * 실드 가득(50): 73.333328 → 실드 몫 51.3으로 전부 깨짐, HP -22
	 * (70으로 HP -21을 맞추면 실드 몫이 49라 실드가 1 남는다)
	 */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion", meta=(ClampMin="0"))
	float FullShieldExplosionDamage = 73.333328f;

	/** 실드 일부 남음: 133.33333 → 실드 전부 깨짐, HP -40 */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion", meta=(ClampMin="0"))
	float PartialShieldExplosionDamage = 133.33333f;

	/** 실드 깨짐(0): 60 → HP -60 */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion", meta=(ClampMin="0"))
	float NoShieldExplosionDamage = 60.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion", meta=(ClampMin="0"))
	float ExplosionPoiseDamage = 30.0f;

	/** 다른 적(실크트랩 제외)이 받는 폭발 피해. 플레이어가 쳐낸 지뢰에만 쓰인다. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion", meta=(ClampMin="0"))
	float EnemyExplosionDamage = 300.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion")
	bool bExplosionCanBeGuarded = false;

	UPROPERTY(EditAnywhere, Category="SilkTrap|Explosion")
	FName ExplosionHitId = TEXT("SilkTrapExplosion");

	/** 맞고 쓰러졌을 때 재생하는 애니메이션(Anim_RecieveDamage_FallBack). */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation")
	TObjectPtr<UAnimSequence> KnockAnim;

	/** KnockAnim에서 몸통이 뒤집혀 바닥에 닿는 시점(초). KnockAnim에 맞춘 값이다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Animation", meta=(ClampMin="0.01"))
	float KnockAnimLandTime = 0.33f;

	/** 맞고 쓰러진 뒤 몸체에 덧씌워 폭발까지 점점 달아오르게 하는 오버레이 머티리얼(M_SilkTrap_HeatOverlay). */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Knock")
	TObjectPtr<UMaterialInterface> HeatOverlayMaterial;

	/** 맞고 쓰러진 뒤 터질 때 쓰는 작은 폭발 이펙트. 비우면 ExplosionFX를 쓴다. */
	UPROPERTY(EditDefaultsOnly, Category="SilkTrap|Knock")
	TObjectPtr<UNiagaraSystem> KnockExplosionFX;

	/** 맞고 쓰러져 바닥에 닿은 뒤 폭발까지의 시간. */
	UPROPERTY(EditAnywhere, Category="SilkTrap|Knock", meta=(ClampMin="0"))
	float KnockFuseTime = 0.5f;

	/** 폭발 없이 쓰러진 뒤 사라지기까지의 시간. */
	UPROPERTY(EditAnywhere, Category="SilkTrap", meta=(ClampMin="0.1"))
	float DeathLifeSpan = 3.0f;

	UPROPERTY(EditAnywhere, Category="SilkTrap", meta=(ClampMin="0"))
	float BuriedTickInterval = 0.1f;

	/** 마지막으로 이 지뢰를 친 액터. 쳐낸 지뢰 폭발의 피해 출처로 쓴다. */
	TWeakObjectPtr<AActor> LastAttacker;

private:
	void Shutdown();
	void DamageInRadius(const FVector& Location, bool bPlayerSide);

	ETerSilkTrapState State = ETerSilkTrapState::Active;
	FTimerHandle KnockFuseTimer;
	FTimerHandle KnockHeatTimer;
	/** 비교용. 수명은 애니메이션 UPROPERTY들이 잡고 있다. */
	const UAnimSequence* CurrentLoopAnim = nullptr;
	bool bDeployingFromCarrier = false;
	/** DetonateUnderCarrier로 터지는 중(플레이어 피해를 퍼펙트 패링 전용으로 바꾼다). */
	bool bCrushedByCarrier = false;
	bool bFollowingDeploymentArc = false;
	FVector DeploymentStart;
	FVector DeploymentEnd;
	float DeploymentElapsed = 0.0f;
	float DeploymentDuration = 1.0f;
	float DeploymentArcHeight = 300.0f;
	bool bDeploymentFolded = false;
	FQuat DeploymentMeshRotation;
	/** 구르며 사출(SetTumbleFlight): 메시 = 최종 자세를 회전 중심 기준 가로축으로 (각도 − 총각도)만큼 돌린 것. */
	FTransform EvaluateTumbleMesh(float Time) const;
	bool bDeploymentTumble = false;
	FTransform TumbleFinalMesh;
	FVector TumblePivot = FVector::ZeroVector;
	FVector TumbleAxis = FVector::RightVector;
	float TumbleSteadySpeed = 0.0f;
	float TumbleKick = 0.0f;
	float TumbleKickTime = 0.06f;
	float TumbleRawTotal = 1.0f;
	float TumbleTotal = 180.0f;
};
