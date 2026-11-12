#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "TerBossGunComponent.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;

UENUM(BlueprintType)
enum class EBossGunSide : uint8 { Both, Left, Right };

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

	UFUNCTION(BlueprintCallable, Category="Boss|Gun")
	void StartFiring(const FBossGunFireSettings& Settings);

	UFUNCTION(BlueprintCallable, Category="Boss|Gun")
	void StopFiring();

	UFUNCTION(BlueprintPure, Category="Boss|Gun")
	bool IsFiring() const { return bFiring; }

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
		TWeakObjectPtr<UNiagaraComponent> Trail;
	};

	void UpdateAimPitch(float DeltaTime);
	void FireShot(bool bLeft);
	// false면 탄이 끝났다(명중/착탄/사거리).
	bool MoveBullet(FBullet& Bullet, float DeltaTime);
	static void EndTrail(FBullet& Bullet);
	void PushAnimState() const;
	bool GetBarrel(bool bLeft, FVector& OutMuzzle, FVector& OutDirection) const;
	AActor* GetAimTarget() const;

	TArray<FBullet> Bullets;
	FBossGunFireSettings FireSettings;
	float AimPitch = 0.0f;
	float ShotTimer = 0.0f;
	float DamageOverride = -1.0f;
	float PoiseDamageOverride = -1.0f;
	bool bFiring = false;
	bool bNextLeft = true;
};
