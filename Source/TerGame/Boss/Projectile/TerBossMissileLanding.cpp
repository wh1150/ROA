#include "Boss/Projectile/TerBossMissileLanding.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"

bool BossMissileLanding::FindPoint(UWorld* World, const AActor* Boss, const ACharacter* Target, const FVector& Center,
	const FRotator& Rotation, const FVector2D& AreaSize, FHitResult& OutGround)
{
	if (!World || !Target) { return false; }
	FCollisionQueryParams LandingQuery(SCENE_QUERY_STAT(BossMissileGround), false, Boss);
	LandingQuery.AddIgnoredActor(Target);
	const float HalfHeight = Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Step = Target->GetCharacterMovement()->MaxStepHeight;
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	// 보스용 NavMesh가 아닌 플레이어 Agent로 검사한다.
	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		const FVector Offset(FMath::FRandRange(-AreaSize.Y * 0.5f, AreaSize.Y * 0.5f),
			FMath::FRandRange(-AreaSize.X * 0.5f, AreaSize.X * 0.5f), 0.0f);
		const FVector Point = Center + Rotation.RotateVector(Offset);
		FNavLocation Projected;
		if (!World->LineTraceSingleByChannel(OutGround, Point + FVector(0, 0, Step),
			Point - FVector(0, 0, HalfHeight + Step), Target->GetCapsuleComponent()->GetCollisionObjectType(), LandingQuery,
			FCollisionResponseParams(Target->GetCapsuleComponent()->GetCollisionResponseToChannels()))
			|| !Target->GetCharacterMovement()->IsWalkable(OutGround)
			|| FMath::Abs(OutGround.ImpactPoint.Z - (Center.Z - HalfHeight)) > Step + 5.0f
			|| !Nav || !Nav->ProjectPointToNavigation(OutGround.ImpactPoint, Projected, FVector(10, 10, Step),
				&Target->GetCharacterMovement()->GetNavAgentPropertiesRef())
			|| FVector::Dist2D(Projected.Location, OutGround.ImpactPoint) > 10.0f) { continue; }
		const FVector CapsuleCenter = OutGround.ImpactPoint + FVector(0, 0, HalfHeight + 2.5f);
		if (!World->OverlapBlockingTestByChannel(CapsuleCenter, FQuat::Identity,
			Target->GetCapsuleComponent()->GetCollisionObjectType(),
			FCollisionShape::MakeCapsule(Target->GetCapsuleComponent()->GetScaledCapsuleRadius(), HalfHeight - 2.0f), LandingQuery))
		{
			return true;
		}
	}
	return false;
}
