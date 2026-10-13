#pragma once

#include "GameFramework/CharacterMovementComponent.h"
#include "TerGroundingCharacterMovementComponent.generated.h"

/** Keeps character Pawns from being treated as walkable floor geometry. */
UCLASS()
class TERGAME_API UTerGroundingCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	virtual bool IsWalkable(const FHitResult& Hit) const override;
	virtual bool FloorSweepTest(FHitResult& OutHit, const FVector& Start, const FVector& End,
		ECollisionChannel TraceChannel, const FCollisionShape& CollisionShape,
		const FCollisionQueryParams& Params, const FCollisionResponseParams& ResponseParam) const override;
};
