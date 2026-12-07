#pragma once

#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "TerBossMissileActor.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UCurveVector;
class UNiagaraSystem;
class UNiagaraComponent;
class UAudioComponent;
class ATerMissileImpactIndicator;

// 한 발의 비행, 착탄과 범위 피해를 담당한다. 메시와 착탄 연출은 파생 BP에서 지정한다.
UCLASS(Blueprintable)
class TERGAME_API ABossMissileActor : public AActor
{
	GENERATED_BODY()

public:
	ABossMissileActor();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Destroyed() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Missile")
	TObjectPtr<USphereComponent> Collision;

	// 액터의 +X가 진행 방향이다. Cylinder의 긴 축(+Z)은 BP에서 Pitch=90도로 맞춘다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Missile")
	TObjectPtr<UStaticMeshComponent> MissileMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Flight", meta=(ClampMin="0.1", Units="s"))
	float FlightDuration = 1.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Flight", meta=(ClampMin="0", Units="cm"))
	float ArcHeight = 600.0f;

	// 0~1 진행에 대해 X=착탄점까지 진행률, Y=좌우 편차, Z=높이. Y/Z는 ArcHeight 배율이다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Flight")
	TObjectPtr<UCurveVector> FlightPathCurve;

	// Sample once at launch; endpoints and impact area remain unchanged.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Flight", meta=(ClampMin="0.1"))
	FVector2D ArcHeightScaleRange = FVector2D(1.0, 1.0);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Flight", meta=(ClampMin="0", Units="cm"))
	float LateralArcSpread = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|VFX")
	TObjectPtr<UNiagaraSystem> FlightSmoke;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|VFX")
	FVector FlightSmokeOffset = FVector(-20.0, 0.0, 0.0);

	// --- 착탄 경고를 조립한 BP. 지정하면 비행 중 진행도를 전달하고 착탄 후 블링크 수명을 분리한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Indicator")
	TSubclassOf<ATerMissileImpactIndicator> ImpactIndicatorClass;

	// --- 경고 BP가 없을 때 사용하는 단일 메시 머테리얼.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Indicator",
		meta=(EditCondition="ImpactIndicatorClass == nullptr", EditConditionHides))
	TObjectPtr<UMaterialInterface> ImpactIndicatorMaterial;

	// --- 착탄면 법선 방향으로 띄우는 거리(cm). z-fighting을 피하며 기본 1cm다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Indicator", meta=(Units="cm"))
	float ImpactIndicatorHeight = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Indicator", meta=(ClampMin="1", Units="cm"))
	float ExplosionRadius = 200.0f;

	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Missile|Combat")
	float ExplosionDamage = 0.0f;

	// Attack identity of the explosion hit (e.g. Ter.Attack.Crunch.Missile).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Combat", meta=(Categories="Ter.Attack"))
	FGameplayTag ExplosionAttackTag;

	/** 폭발 피해 대상의 피격 VFX를 선택합니다. Ter.VFX.Hit.None이면 접촉·피격 VFX를 끕니다. 착탄 폭발 연출은 유지합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|VFX", meta=(Categories="Ter.VFX.Hit"))
	FGameplayTag ExplosionEffectTag;

	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Missile|Combat")
	float ExplosionPoiseDamage = 0.0f;

	/** Explosion reaction stage. Unspecified = Light. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat|Reaction", meta=(Categories="Ter.Combat.Reaction"))
	FGameplayTag ExplosionReactionStage;

	// Empty disables the impact screen effect. Strength and timing use the shared library entry.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="ScreenEffect", meta=(Categories="Ter.ScreenEffect"))
	FGameplayTag ScreenEffectEntryTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="ScreenEffect", meta=(ClampMin="0", Units="cm"))
	float ScreenEffectInnerRadius = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="ScreenEffect", meta=(ClampMin="0", Units="cm"))
	float ScreenEffectOuterRadius = 1000.0f;

	// 보스별 사운드 카탈로그 태그. 기본값은 크런치 태그다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Sound", meta=(Categories="Ter.Sound"))
	FGameplayTag LaunchSoundTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Sound", meta=(Categories="Ter.Sound"))
	FGameplayTag WarningSoundTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Missile|Sound", meta=(Categories="Ter.Sound"))
	FGameplayTag ExplodeSoundTag;

	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Missile|Indicator")
	TObjectPtr<UStaticMeshComponent> ImpactIndicator;

	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Missile|Indicator")
	TObjectPtr<ATerMissileImpactIndicator> IndicatorActor;

	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Missile|Flight")
	bool bIsFlying = false;

	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Missile|Flight")
	bool bHasImpacted = false;

	// SpawnActor 이후 호출한다. InTargetLocation은 지면 Trace로 확정한 월드 착탄점이다.
	UFUNCTION(BlueprintCallable, Category="Missile")
	bool Launch(FVector InTargetLocation, FVector InGroundNormal = FVector(0.0, 0.0, 1.0));

	// 벽/지면 접촉 또는 지정 착탄점 도달 때 한 번 호출한다. 연출을 생성한 뒤 액터를 제거한다.
	UFUNCTION(BlueprintImplementableEvent, Category="Missile")
	void OnImpact(const FHitResult& Hit);

private:
	void Impact(const FHitResult& Hit);
	void ApplyExplosionDamage(const FVector& Origin);
	void ClearImpactIndicator();
	void StopFlightSmoke();
	void StopFlightSound();
	TWeakObjectPtr<UAudioComponent> FlightSoundComponent;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> FlightSmokeComponent;
	FVector StartLocation = FVector::ZeroVector;
	FVector TargetLocation = FVector::ZeroVector;
	float ElapsedTime = 0.0f;
	float FlightArcHeight = 0.0f;
	float FlightLateralOffset = 0.0f;
};
