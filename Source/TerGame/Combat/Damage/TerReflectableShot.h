#pragma once

#include "CoreMinimal.h"

/**
 * 퍼펙트 가드로 되돌려 보낼 수 있는 탄의 정보다. 쏜 쪽이 Dispatch 시 채우고, 막은 쪽이 반사에 사용한다.
 * 같은 Dispatch 안에서만 쓰는 네이티브 데이터라 복제하지 않는다.
 */
struct TERGAME_API FTerReflectableShot
{
	/** 반사 탄이 맞힌 대상에 주는 poise 피해. 원래 탄의 값이다. 체력 피해는 반사한 쪽 공격력으로 정한다. */
	float PoiseDamage = 0.0f;
	/** 반사 탄의 비행 속도(cm/s). */
	float BulletSpeed = 6000.0f;
	/** 날아오는 탄 트레일이 맞은 지점에 닿기까지의 시간(초). 이 시점에 반사 트레일을 시작해야 끊김 없이 이어진다. */
	float ArrivalDelay = 0.0f;
};
