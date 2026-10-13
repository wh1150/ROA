#include "Character/Movement/TerGroundingCharacterMovementComponent.h"

#include "GameFramework/Pawn.h"
#include "Physics/TerPhysics.h"

bool UTerGroundingCharacterMovementComponent::IsWalkable(const FHitResult& Hit) const
{
	if (Hit.GetActor() && Hit.GetActor()->IsA<APawn>())
	{
		return false;
	}

	return Super::IsWalkable(Hit);
}

bool UTerGroundingCharacterMovementComponent::FloorSweepTest(FHitResult& OutHit, const FVector& Start,
	const FVector& End, const ECollisionChannel TraceChannel, const FCollisionShape& CollisionShape,
	const FCollisionQueryParams& Params, const FCollisionResponseParams& ResponseParam) const
{
	FCollisionResponseParams FloorResponseParam = ResponseParam;
	FloorResponseParam.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	FloorResponseParam.CollisionResponse.SetResponse(TerObjectType::Player, ECR_Ignore);
	FloorResponseParam.CollisionResponse.SetResponse(TerObjectType::Enemy, ECR_Ignore);

	return Super::FloorSweepTest(OutHit, Start, End, TraceChannel, CollisionShape, Params, FloorResponseParam);
}
