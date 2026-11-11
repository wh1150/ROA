#pragma once

#include "CoreMinimal.h"

class ACharacter;
class AActor;
class UWorld;
struct FHitResult;

namespace BossMissileLanding
{
	// 착탄 중심(Center, Rotation 방향)의 AreaSize(가로 X, 세로 Y) 직사각형 안에서 타겟이 설 수 있는 지면 한 점을 고른다.
	// 보스용이 아니라 타겟(플레이어) NavAgent와 캡슐로 검사하며, 최대 8번 다시 뽑는다. 찾지 못하면 false.
	TERGAME_API bool FindPoint(UWorld* World, const AActor* Boss, const ACharacter* Target, const FVector& Center,
		const FRotator& Rotation, const FVector2D& AreaSize, FHitResult& OutGround);
}
