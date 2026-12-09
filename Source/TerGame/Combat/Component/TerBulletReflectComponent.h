#pragma once

#include "Components/ActorComponent.h"
#include "TerBulletReflectComponent.generated.h"

struct FCollisionQueryParams;
struct FHitResult;
struct FTerReflectableShot;

/**
 * 총알 반사 스킬(Ter.Skill.Guard.BulletReflect): 퍼펙트 가드한 탄을 조준 방향으로 되돌려 보낸다.
 * 조준은 락온 대상 → 카메라가 보는 지점 → 캐릭터 정면 순이다. 반사 탄은 히트스캔이며, 트레일이 닿는 시점에 플레이어 공격력 기반 피해를 준다.
 */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerBulletReflectComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerBulletReflectComponent();

	/** 스킬과 내부 쿨타임을 확인하고 반사한다. 반사했으면 true. 서버에서만 동작한다. */
	bool TryReflect(const FTerReflectableShot& Shot, const FHitResult& GuardHit);

protected:
	/** 반사 탄의 최대 사거리(cm)입니다. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Bullet Reflect", meta=(ClampMin="100.0", Units="cm"))
	float ReflectRange = 5000.0f;

	/** 반사 사이 최소 간격(초)입니다. 간격 안에 막은 탄은 쏜 쪽의 기존 튕김 연출만 나옵니다. 0이면 모든 탄을 반사합니다. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Bullet Reflect", meta=(ClampMin="0.0", Units="s"))
	float ReflectInternalCooldown = 0.0f;

	/** 반사 탄 피해 = 맞힌 순간의 플레이어 공격력 × 이 값입니다. 0.5면 공격력의 절반입니다. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Bullet Reflect", meta=(ClampMin="0.0"))
	float ReflectAttackPowerMultiplier = 0.5f;

private:
	FVector ResolveAimPoint(const FVector& Pivot, const FCollisionQueryParams& Query) const;

	double LastReflectTime = -1.0e9;
};
