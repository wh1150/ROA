#pragma once

#include "CoreMinimal.h"

class ACharacter;
struct FCollisionShape;

namespace TerRideWall
{
	TERGAME_API bool Sweep(const UWorld& World, const FVector& Start, const FVector& End,
		const FCollisionShape& Shape, FHitResult& Hit);
	TERGAME_API bool SweepRider(const ACharacter& Rider, const FVector& End, FHitResult& Hit);
}
