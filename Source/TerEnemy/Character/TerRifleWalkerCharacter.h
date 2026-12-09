#pragma once

#include "CoreMinimal.h"
#include "TerWalkerCharacter.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Combat/Damage/TerReflectableShot.h"
#include "TerRifleWalkerCharacter.generated.h"

struct FTerPlayerActionStateMessage;
class UNiagaraComponent;
class UNiagaraSystem;
class UMeshComponent;
class UTerBulletSurfaceProfile;

UCLASS(Abstract)
class TERENEMY_API ATerRifleWalkerCharacter : public ATerWalkerCharacter
{
	GENERATED_BODY()

public:
	ATerRifleWalkerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetCombatAnimUpdate(bool bInCombat) override;
	
	bool GetMuzzleRay(FVector& OutStart, FVector& OutDirection) const;
	void PlayMuzzleFlash(const FVector& ShotStart, const FVector& ShotDirection);
	void PlayWarningEyeLightVFX();
	void StopWarningEyeLightVFX();
	void BeginFireWarning(ATerCharacter* Player);
	bool EndFireWarning(const ATerCharacter* ShotTarget = nullptr);
	bool TraceCombatLine(const FVector& Start, const FVector& End, FHitResult& OutHit, const AActor* IgnoredActor = nullptr) const;
	void BreakBreakablesAlongShot(const FVector& Start, const FVector& End) const;
	void PlayShotVFX(const FVector& ShotStart, const FVector& TraceEnd, const FVector& ShotDirection, const FHitResult& ShotVFXHit);
	/** Cosmetic ricochet after a successful bullet parry; never dispatches damage. */
	void PlayDeflectedShotVFX(const FHitResult& GuardHit);
	/** 플레이어가 총알 반사 스킬로 되돌려 보낼 수 있도록 이 탄의 poise 피해·속도·도착 시간을 담는다. */
	FTerReflectableShot MakeReflectableShot(float PoiseDamage, const FHitResult& PlayerHit) const;

protected:
	static const FName MuzzleSocket;

	// "Rifle" 태그가 붙은 총 메시(스태틱·스켈레탈 모두). "Muzzle"·"Ejection" 소켓을 쓴다.
	UPROPERTY()
	TObjectPtr<UMeshComponent> RifleMesh;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TObjectPtr<UNiagaraSystem> BulletVFX;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TObjectPtr<UNiagaraSystem> ShellEjectionVFX;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TObjectPtr<UNiagaraSystem> ObstacleImpactVFX;

	/** Surface-dependent environment VFX and decals. Empty keeps the legacy obstacle effect. */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TObjectPtr<UTerBulletSurfaceProfile> BulletSurfaceProfile;

	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "1.0"))
	float BulletSpeed = 6000.f;

	void HandleWarningDash(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message);
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TObjectPtr<UNiagaraSystem> WarningEyeLightSystem;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|VFX")
	TArray<TObjectPtr<UNiagaraSystem>> MuzzleFlashSystems;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> WarningEyeLightComponent;

	FGameplayMessageListenerHandle WarningDashListener;
	TWeakObjectPtr<ATerCharacter> WarningTarget;
	bool bWarningDodged = false;
	int32 NextMuzzleFlashIndex = 0;
};
