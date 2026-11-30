#include "TerWalkerPatrolBox.h"
#include "Components/BoxComponent.h"
#include "NavigationSystem.h"

ATerWalkerPatrolBox::ATerWalkerPatrolBox()
{
	Area = CreateDefaultSubobject<UBoxComponent>(TEXT("Area"));
	Area->InitBoxExtent(FVector(1000.f, 1000.f, 200.f));
	Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Area->SetGenerateOverlapEvents(false);
	Area->SetCanEverAffectNavigation(false);
	Area->SetHiddenInGame(true);
	Area->ShapeColor = FColor(255, 140, 0);
	RootComponent = Area;
}

bool ATerWalkerPatrolBox::IsInWanderArea(const FVector& Location) const
{
	const FVector Local = Area->GetComponentTransform().InverseTransformPosition(Location);
	const FVector Extent = Area->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y;
}

// 박스 범위 내 랜덤 위치 구해서 인자에 담아준다.
bool ATerWalkerPatrolBox::PickWanderPoint(FVector& OutLocation) const
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation) return false;

	const FTransform& Transform = Area->GetComponentTransform();
	const FVector Extent = Area->GetUnscaledBoxExtent();
	const FVector ProjectExtent(100.f, 100.f, Area->GetScaledBoxExtent().Z + 200.f);
	for (int32 Try = 0; Try < 8; ++Try)
	{
		const FVector Local(FMath::FRandRange(-Extent.X, Extent.X), FMath::FRandRange(-Extent.Y, Extent.Y), 0.f);
		FNavLocation Projected;
		if (Navigation->ProjectPointToNavigation(Transform.TransformPosition(Local), Projected, ProjectExtent)
			&& IsInWanderArea(Projected.Location))
		{
			OutLocation = Projected.Location;
			return true;
		}
	}
	return false;
}
