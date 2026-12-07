#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "TerBossGunComponent.generated.h"

class UAudioComponent;
class UNiagaraComponent;
class UNiagaraSystem;

UENUM(BlueprintType)
enum class EBossGunSide : uint8 { Both, Left, Right };

UENUM(BlueprintType)
enum class EBossGunAim : uint8
{
	// 포탑은 ABP가 타겟을 따라 돌린다.
	Track,
	// 구간 동안 포탑이 몸 정면 기준 SweepFromYaw -> SweepToYaw로 돈다(타겟을 보지 않는다).
	Sweep,
	// 박음질: 포탑은 타겟을 따라 돌고, 총구는 바닥의 한 점을 노린다. 그 점의 거리가 구간 동안
	// (시작 때 타겟 거리 + StitchFromOffset) -> (+ StitchToOffset)로 늘어나 탄착이 바닥을 따라 타겟에게 걸어온다.
	Stitch,
	// 집중: 포탑 가운데(포탑 뼈 기준)가 타겟을 보고, 양쪽 총구의 탄이 타겟으로 모인다(그랩 포로처럼 가까운 타겟).
	Focus
};

// 사격 구간 하나의 설정. 노티파이 스테이트(Boss Gun Fire)가 넘긴다.
USTRUCT(BlueprintType)
struct FBossGunFireSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun")
	EBossGunSide Guns = EBossGunSide::Both;

	// 발사 간격(초). 양쪽이면 좌우가 번갈아 이 간격으로 한 발씩 쏜다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun", meta=(ClampMin="0.02", Units="s"))
	float FireInterval = 1.0f / 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun", meta=(ClampMin="0", Units="deg"))
	float Spread = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun")
	EBossGunAim Aim = EBossGunAim::Track;

	// Sweep: 몸 정면 기준 포탑 각도(+는 오른쪽). 구간 길이 동안 From -> To로 일정하게 돈다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun", meta=(EditCondition="Aim==EBossGunAim::Sweep", Units="deg"))
	float SweepFromYaw = -60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun", meta=(EditCondition="Aim==EBossGunAim::Sweep", Units="deg"))
	float SweepToYaw = 60.0f;

	// Stitch: 구간 시작 때 타겟까지의 수평 거리에 더한다(-는 타겟 앞, +는 타겟 뒤).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun", meta=(EditCondition="Aim==EBossGunAim::Stitch", Units="cm"))
	float StitchFromOffset = -800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun", meta=(EditCondition="Aim==EBossGunAim::Stitch", Units="cm"))
	float StitchToOffset = 400.0f;

	// Stitch: 0보다 크면 탄착 앞줄이 타겟 기준(StitchFromOffset) 대신 보스에서 이 거리에서 시작한다(보스 바로 앞부터 밀고 나감).
	// 쏘지 않는 구간(bHoldFire)은 이 시작선을 겨누고 기다린다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun", meta=(EditCondition="Aim==EBossGunAim::Stitch", ClampMin="0", Units="cm"))
	float StitchStartDistance = 0.0f;

	// 0보다 크면 탄마다 바닥 조준점을 조준 방향의 옆으로 이 폭 안에서 흩는다. 탄착이 부채꼴이 아니라 가로 앞줄로 깔린다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun", meta=(ClampMin="0", Units="cm"))
	float LaneWidth = 0.0f;

	// 착탄 이펙트를 큰 것(HeavyImpactFX)으로 쓴다. 바닥을 따라 오는 먼지 줄이 잘 보이게.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun")
	bool bHeavyImpact = false;

	// 0보다 크면 탄은 날아가는 도중 사람을 통과하고, 바닥 착탄 지점의 이 반경 안에서만 맞힌다(박음질).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun", meta=(ClampMin="0", Units="cm"))
	float ImpactRadius = 0.0f;

	// 쏘지 않고 조준만 한다(예고/전환 구간). 조준선은 켤 수 있다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun")
	bool bHoldFire = false;

	// 총구에서 조준 방향으로 붉은 조준선을 그린다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Gun")
	bool bLaser = false;
};

// 포탑 기관총. 탄은 액터 없이 목록으로 날리며 매 틱 이동 구간을 스윕한다(눈에 보이는 빠른 탄).
// 좌우 방향은 실제 총열(포탑 회전)을 따르고, 위아래는 타겟을 향한 조준 피치를 쓴다(ABP GunRotL/R로 총도 꺾는다).
// 쏘지 않고 날아가는 탄도 없으면 틱을 끈다.
UCLASS(ClassGroup=(Boss), meta=(BlueprintSpawnableComponent))
class TERGAME_API UBossGunComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBossGunComponent();

	// Duration: 구간 길이(Sweep 진행에 쓴다). Source: 시작한 쪽(노티파이). 이어 붙은 구간은 다음 시작이
	// 이전 끝보다 먼저 올 수 있어서, 끝낼 때 같은 Source인지 확인한다.
	void StartFiring(const FBossGunFireSettings& Settings, float Duration = 0.0f, const UObject* Source = nullptr);

	// Source가 있으면 그 쪽이 시작한 사격일 때만 멈춘다.
	void StopFiringFrom(const UObject* Source);

	// 과열: 총구 연기를 피우고 약점 HurtBox(WeakPointHurtBox)가 받는 피해를 OverheatWeakPointMultiplier배로 올린다.
	UFUNCTION(BlueprintCallable, Category="Boss|Gun")
	void SetOverheated(bool bOverheated);

	// 다른 원인(다리 파괴로 넘어짐 등)이 올리는 약점 배율. 과열 배율과 겹치면 큰 쪽을 쓴다. 1이면 끈다.
	void SetWeakPointBonus(float Multiplier);

	// 지금 약점 HurtBox(WeakPointHurtBox)에 걸린 피해 배율(과열/보너스 중 큰 쪽, 꺼져 있으면 1).
	float GetWeakPointMultiplier() const { return FMath::Max(bOverheatedNow ? OverheatWeakPointMultiplier : 1.0f, WeakPointBonus); }

	// 켜 있는 동안 포탑이 타겟을 따라 돌지 않고 몽타주에 구운 자세(가산 회전 0)로 돌아가 고정된다(다리 파괴로 넘어짐 등).
	void SetTurretLocked(bool bLocked);

	// 잠글 때 돌아 있던 포탑이 애니메이션 자세로 돌아가는 보간 속도(FInterpTo).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun", meta=(ClampMin="0"))
	float TurretLockReturnSpeed = 6.0f;

	UFUNCTION(BlueprintCallable, Category="Boss|Gun")
	void StopFiring();

	UFUNCTION(BlueprintPure, Category="Boss|Gun")
	bool IsFiring() const { return bFiring; }

	// -1이면 Sweep 각도를 좌우 반전한다(패턴이 활성화마다 정한다).
	void SetSweepMirror(bool bMirror) { SweepSign = bMirror ? -1.0f : 1.0f; }
	// Stitch 중 포탑이 몸 기준으로 돌 수 있는 최대 속도(도/초). 0이면 제한 없음. 값은 GA(StitchTurnSpeed)가 정한다.
	void SetStitchTurnSpeed(float DegreesPerSecond) { StitchTurnSpeed = FMath::Max(0.0f, DegreesPerSecond); }

	// 패턴 시트 값으로 탄 피해를 바꿀 때. 음수면 기본값(BulletDamage/BulletPoiseDamage)을 쓴다.
	void SetDamageOverride(float Damage, float PoiseDamage) { DamageOverride = Damage; PoiseDamageOverride = PoiseDamage; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun", meta=(ClampMin="100", Units="cm/s"))
	float BulletSpeed = 7000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun", meta=(ClampMin="100", Units="cm"))
	float BulletRange = 4000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun", meta=(ClampMin="1", Units="cm"))
	float BulletRadius = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Damage", meta=(ClampMin="0"))
	float BulletDamage = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Damage", meta=(ClampMin="0"))
	float BulletPoiseDamage = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Damage", meta=(Categories="Ter.Combat.Reaction"))
	FGameplayTag BulletReactionStage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Damage")
	bool bBulletCanBeGuarded = true;

	// 총열 끝(총구)과 총열 뒤쪽 뼈. 총열 방향 = 뒤 -> 끝.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun")
	FName LeftMuzzleBone = TEXT("weapon_2_l");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun")
	FName LeftBreechBone = TEXT("weapon_1_l");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun")
	FName RightMuzzleBone = TEXT("weapon_2_r");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun")
	FName RightBreechBone = TEXT("weapon_1_r");

	// 포탑 회전축 뼈. Stitch 조준 각도를 여기서 잰다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun")
	FName TurretBone = TEXT("turrete");

	// 총구 뼈에서 총열 방향으로 더 나간 실제 총구 위치(월드 cm).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun", meta=(Units="cm"))
	float MuzzleForwardOffset = 0.0f;

	// 조준 피치가 타겟을 따라가는 속도와 한도(+는 위).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Aim", meta=(ClampMin="0", Units="deg/s"))
	float AimPitchSpeed = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Aim", meta=(Units="deg"))
	float MinAimPitch = -35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Aim", meta=(Units="deg"))
	float MaxAimPitch = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|FX")
	TObjectPtr<UNiagaraSystem> TrailFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|FX")
	TObjectPtr<UNiagaraSystem> MuzzleFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|FX")
	TObjectPtr<UNiagaraSystem> ImpactFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|FX")
	TObjectPtr<UNiagaraSystem> HeavyImpactFX;

	// Stitch 예측 조준에 쓰는 타겟 속도를 따라가는 빠르기(VInterpTo 속도, 클수록 즉각). 0이면 보간 없이 그대로 쓴다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Aim", meta=(ClampMin="0"))
	float StitchLeadSmoothing = 2.0f;

	// Stitch 조준점의 최소 거리(너무 가까우면 총구가 숙일 수 있는 한도를 넘는다).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Aim", meta=(ClampMin="0", Units="cm"))
	float MinStitchRange = 600.0f;

	// 조준선(User.BeamStart/BeamEnd/WarningProgress).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|FX")
	TObjectPtr<UNiagaraSystem> LaserFX;

	// 과열 중 총구에 붙는 반복 연기.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|FX")
	TObjectPtr<UNiagaraSystem> OverheatFX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Overheat")
	FName WeakPointHurtBox = TEXT("Hurtbox_Turret");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Overheat", meta=(ClampMin="1"))
	float OverheatWeakPointMultiplier = 2.0f;

	// 사운드 카탈로그 태그. 비우면 그 소리를 내지 않는다.
	// 연사 루프: 실제로 쏘는 동안(bHoldFire 제외) 총구에 붙어 돈다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Sound", meta=(Categories="Ter.Sound"))
	FGameplayTag FireLoopSoundTag;
	// 사격이 완전히 끝날 때(StopFiring) 한 번.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Sound", meta=(Categories="Ter.Sound"))
	FGameplayTag SpinDownSoundTag;
	// 바닥 착탄. ImpactSoundInterval마다 최대 한 번만 낸다(연사 탄마다 내면 뭉갠다).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Sound", meta=(Categories="Ter.Sound"))
	FGameplayTag ImpactSoundTag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Sound", meta=(ClampMin="0", Units="s"))
	float ImpactSoundInterval = 0.12f;
	// 과열 시작 때 한 번.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss|Gun|Sound", meta=(Categories="Ter.Sound"))
	FGameplayTag OverheatSoundTag;

	// 디버그: 탄 경로와 총열 방향을 그린다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss|Gun")
	bool bDrawDebug = false;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FBullet
	{
		FVector Location = FVector::ZeroVector;
		FVector Direction = FVector::ForwardVector;
		float Remaining = 0.0f;
		bool bHeavy = false;
		float ImpactRadius = 0.0f;
		TWeakObjectPtr<UNiagaraComponent> Trail;
	};

	void UpdateAimPitch(float DeltaTime);
	void FireShot(bool bLeft);
	// false면 탄이 끝났다(명중/착탄/사거리).
	bool MoveBullet(FBullet& Bullet, float DeltaTime);
	static void EndTrail(FBullet& Bullet);
	// 플레이어(또는 저스트 회피 감지기)에게 피해를 보낸다. 탄을 멈춰야 하면(플레이어 명중) true.
	bool TryHitVictim(const FHitResult& Hit, const FVector& Direction);
	void PushAnimState() const;
	// 쏘는 중이면 연사 루프를 켜고, 아니면 끈다. StopFiring에서는 스핀다운을 낸다.
	void UpdateFireSound(bool bSpinDown);
	TWeakObjectPtr<UAudioComponent> FireLoopSound;
	double NextImpactSoundTime = 0.0;
	bool GetBarrel(bool bLeft, FVector& OutMuzzle, FVector& OutDirection) const;
	AActor* GetAimTarget() const;

	void UpdateSweep(float DeltaTime);
	void UpdateLasers();
	void ClearLasers();
	// Sweep(정해진 각도)과 Stitch(타겟 예측 위치)는 포탑 각도를 컴포넌트가 정한다.
	bool IsTurretOverridden() const { return bFiring && FireSettings.Aim != EBossGunAim::Track; }
	void UpdateTurretLock(float DeltaTime) const;
	bool bTurretLocked = false;

	TArray<FBullet> Bullets;
	FBossGunFireSettings FireSettings;
	float FireDuration = 0.0f;
	float FireElapsed = 0.0f;
	float SweepYaw = 0.0f;
	float SweepSign = 1.0f;
	// Focus: smoothed offset between the body-relative aim and the measured barrel line (the anim twists the body).
	float TurretTwistYaw = 0.0f;
	bool bHasTurretTwist = false;
	float StitchBaseDistance = 0.0f;
	FVector SmoothedLeadVelocity = FVector::ZeroVector;
	bool bSnapStitchYaw = false;
	float StitchTurnSpeed = 0.0f;
	TWeakObjectPtr<const UObject> FireSource;
	TWeakObjectPtr<UNiagaraComponent> Lasers[2];
	TWeakObjectPtr<UNiagaraComponent> OverheatSmoke[2];
	bool bOverheatedNow = false;
	float WeakPointBonus = 1.0f;
	void ApplyWeakPointMultiplier();
	float AimPitch = 0.0f;
	float ShotTimer = 0.0f;
	float DamageOverride = -1.0f;
	float PoiseDamageOverride = -1.0f;
	bool bFiring = false;
	bool bNextLeft = true;
};
