#include "TerAttackAreaComponent.h"

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UTerAttackAreaComponent::UTerAttackAreaComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UTerAttackAreaComponent::StartArea(const FTransform& InTransform, const FCollisionShape& InShape,
	ECollisionChannel InChannel, UAnimNotifyState* Source)
{
	if (bActive || !Source || InTransform.ContainsNaN())
	{
		return false;
	}
	if (InShape.IsSphere())
	{
		if (!FMath::IsFinite(InShape.GetSphereRadius()) || InShape.GetSphereRadius() <= 0.0f)
		{
			return false;
		}
	}
	else if (InShape.IsBox())
	{
		const FVector Extent = InShape.GetBox();
		if (Extent.ContainsNaN() || Extent.GetMin() <= 0.0)
		{
			return false;
		}
	}
	else
	{
		return false;
	}
	Center = InTransform.GetLocation();
	Rotation = InTransform.GetRotation();
	CollisionShape = InShape;
	CollisionChannel = InChannel;
	ActiveSource = Source;
	HitActors.Reset();
	bActive = true;
	++AreaRevision;
	UpdateArea(Source);
	return true;
}

bool UTerAttackAreaComponent::IsAreaActive(const UAnimNotifyState* Source) const
{
	return bActive && ActiveSource.Get() == Source;
}

void UTerAttackAreaComponent::UpdateArea(UAnimNotifyState* Source)
{
	UWorld* World = GetWorld();
	if (!IsAreaActive(Source) || !World || World->WorldType == EWorldType::EditorPreview)
	{
		return;
	}
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerAttackArea), false, GetOwner());
	TArray<AActor*> AttachedActors;
	if (AActor* Owner = GetOwner())
	{
		Owner->GetAttachedActors(AttachedActors, true, true);
		QueryParams.AddIgnoredActors(AttachedActors);
	}
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByChannel(Overlaps, Center, Rotation, CollisionChannel, CollisionShape, QueryParams);
	TArray<TWeakObjectPtr<AActor>> NewHits;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Actor = Overlap.GetActor();
		if (IsValid(Actor) && !HitActors.Contains(Actor))
		{
			HitActors.Add(Actor);
			NewHits.Add(Actor);
		}
	}
	const uint32 CurrentRevision = AreaRevision;
	for (const TWeakObjectPtr<AActor>& Actor : NewHits)
	{
		if (Actor.IsValid())
		{
			OnAreaHit.Broadcast(Actor.Get());
		}
		if (AreaRevision != CurrentRevision)
		{
			break;
		}
	}
}

void UTerAttackAreaComponent::EndArea(UAnimNotifyState* Source)
{
	if (bActive && (!Source || IsAreaActive(Source)))
	{
		bActive = false;
		ActiveSource.Reset();
		HitActors.Reset();
		++AreaRevision;
	}
}

void UTerAttackAreaComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EndArea();
	Super::EndPlay(EndPlayReason);
}
