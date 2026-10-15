#pragma once

#include "CoreMinimal.h"

class ABossBaseCharacter;
class ACharacter;
class UAnimMontage;
struct FHitResult;
struct FBossLeapParams;

// 실제 Character 캡슐과 지면을 검사한다. NavMesh 투영이 충돌 검사를 대신하지 않는다.
namespace BossMovementSafety
{
	bool ClearSegment(const ACharacter* Boss, const FVector& Start, const FVector& End, FHitResult* OutHit = nullptr);
	bool GroundLocation(const ABossBaseCharacter* Boss, const FVector& Desired, FVector& OutCenter);
	bool GroundPath(const ABossBaseCharacter* Boss, const FVector& Start, const FVector& End);
	bool LeapPath(const ABossBaseCharacter* Boss, const FVector& Start, const FVector& Direction,
		const FBossLeapParams& Params, FVector& OutLanding);
	bool MontagePath(const ABossBaseCharacter* Boss, const UAnimMontage* Montage, const FVector& Start,
		const FQuat& Rotation);
}
