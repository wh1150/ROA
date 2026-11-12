#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerSniperWalkerBullet.generated.h"

class ATerCharacter;
class ATerWalkerCharacter;

/**
 * Sniper Walker 의 총알. 실제로 날아가므로 발사 후에도 가드·회피할 수 있다.
 * 아군 Walker 는 통과하고, 벽에 맞거나 플레이어에게 맞으면(가드 포함) 사라진다. 대쉬 무적 중인 플레이어는 통과한다.
 * 외형(Niagara 등)은 이 클래스를 상속한 BP 에서 추가한다.
 */
UCLASS()
class TERENEMY_API ATerSniperWalkerBullet : public AActor
{
	GENERATED_BODY()

public:
	ATerSniperWalkerBullet();
	void InitializeBullet(ATerWalkerCharacter* InShooter, const FVector& InDirection, float InDamage, float InPoiseDamage);
	virtual void Tick(float DeltaTime) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bullet")
	TObjectPtr<USceneComponent> BulletRoot;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Bullet", meta = (ForceUnits = "cm/s", ClampMin = "1.0"))
	float Speed = 6000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Bullet", meta = (Units = "cm", ClampMin = "0.0"))
	float MaxDistance = 6000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Bullet", meta = (Units = "cm", ClampMin = "0.0"))
	float CollisionRadius = 5.f;

private:
	bool HandleTargetHit(ATerCharacter& Player, const FHitResult& Hit);

	TWeakObjectPtr<ATerWalkerCharacter> Shooter;
	FVector Direction = FVector::ForwardVector;
	float Damage = 0.f;
	float PoiseDamage = 0.f;
	float TravelledDistance = 0.f;

	// 대쉬 무적으로 통과한 플레이어는 같은 총알에 다시 맞지 않는다.
	TArray<TWeakObjectPtr<AActor>> PassedActors;
};
