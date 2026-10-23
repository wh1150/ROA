#include "TerAttackAreaComponent.h"

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UTerAttackAreaComponent::UTerAttackAreaComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UTerAttackAreaComponent::FArea* UTerAttackAreaComponent::FindArea(const UAnimNotifyState* Source)
{
	return Source ? Areas.FindByPredicate([Source](const FArea& Area) { return Area.Source.Get() == Source; }) : nullptr;
}

const UTerAttackAreaComponent::FArea* UTerAttackAreaComponent::FindArea(const UAnimNotifyState* Source) const
{
	return const_cast<UTerAttackAreaComponent*>(this)->FindArea(Source);
}

bool UTerAttackAreaComponent::StartArea(const FTerAttackAreaRequest& Request)
{
	if (!Request.Source || FindArea(Request.Source) || Request.Transform.ContainsNaN())
	{
		return false;
	}
	if (Request.Shape.IsSphere())
	{
		if (!FMath::IsFinite(Request.Shape.GetSphereRadius()) || Request.Shape.GetSphereRadius() <= 0.0f)
		{
			return false;
		}
	}
	else if (Request.Shape.IsBox())
	{
		const FVector Extent = Request.Shape.GetBox();
		if (Extent.ContainsNaN() || Extent.GetMin() <= 0.0)
		{
			return false;
		}
	}
	else
	{
		return false;
	}
	// Drop areas whose notify object is gone so the list cannot grow.
	Areas.RemoveAll([](const FArea& Area) { return !Area.Source.IsValid(); });
	FArea& Area = Areas.AddDefaulted_GetRef();
	Area.Source = Request.Source;
	Area.AttackSourceOverride = Request.AttackSourceOverride;
	Area.Center = Request.Transform.GetLocation();
	Area.Rotation = Request.Transform.GetRotation();
	Area.Shape = Request.Shape;
	Area.Channel = Request.Channel;
	Area.ProfileName = Request.ProfileName;
	Area.RehitInterval = FMath::IsFinite(Request.RehitInterval) ? FMath::Max(0.0f, Request.RehitInterval) : 0.0f;
	++AreaRevision;
	UpdateArea(Request.Source);
	return true;
}

bool UTerAttackAreaComponent::IsAreaActive(const UAnimNotifyState* Source) const
{
	return FindArea(Source) != nullptr;
}

bool UTerAttackAreaComponent::GetAreaTransform(const UAnimNotifyState* Source, FVector& OutCenter,
	FQuat& OutRotation) const
{
	const FArea* Area = FindArea(Source);
	if (!Area)
	{
		return false;
	}
	OutCenter = Area->Center;
	OutRotation = Area->Rotation;
	return true;
}

void UTerAttackAreaComponent::UpdateArea(UAnimNotifyState* Source, const FTransform* NewTransform)
{
	FArea* Area = FindArea(Source);
	if (!Area || (NewTransform && NewTransform->ContainsNaN()))
	{
		return;
	}
	const FVector Start = Area->Center;
	if (NewTransform)
	{
		Area->Center = NewTransform->GetLocation();
		Area->Rotation = NewTransform->GetRotation();
	}
	UWorld* World = GetWorld();
	if (!World || World->WorldType == EWorldType::EditorPreview)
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
	TArray<AActor*, TInlineAllocator<8>> FoundActors;
	if (NewTransform && !Start.Equals(Area->Center, 1.0))
	{
		TArray<FHitResult> SweepHits;
		if (Area->ProfileName.IsNone())
		{
			World->SweepMultiByChannel(SweepHits, Start, Area->Center, Area->Rotation, Area->Channel, Area->Shape,
				QueryParams);
		}
		else
		{
			World->SweepMultiByProfile(SweepHits, Start, Area->Center, Area->Rotation, Area->ProfileName, Area->Shape,
				QueryParams);
		}
		for (const FHitResult& Hit : SweepHits)
		{
			FoundActors.Add(Hit.GetActor());
		}
	}
	else
	{
		TArray<FOverlapResult> Overlaps;
		if (Area->ProfileName.IsNone())
		{
			World->OverlapMultiByChannel(Overlaps, Area->Center, Area->Rotation, Area->Channel, Area->Shape, QueryParams);
		}
		else
		{
			World->OverlapMultiByProfile(Overlaps, Area->Center, Area->Rotation, Area->ProfileName, Area->Shape,
				QueryParams);
		}
		for (const FOverlapResult& Overlap : Overlaps)
		{
			FoundActors.Add(Overlap.GetActor());
		}
	}
	const double Now = World->GetTimeSeconds();
	TArray<TWeakObjectPtr<AActor>, TInlineAllocator<8>> NewHits;
	for (AActor* Actor : FoundActors)
	{
		// Several components of one actor share its entry, so it is hit once per pass.
		if (!IsValid(Actor))
		{
			continue;
		}
		const double* LastHitTime = Area->HitTimes.Find(Actor);
		if (!LastHitTime || (Area->RehitInterval > 0.0f && Now - *LastHitTime >= Area->RehitInterval))
		{
			Area->HitTimes.Add(Actor, Now);
			NewHits.Add(Actor);
		}
	}
	// Listeners may start or end areas, which invalidates Area; stop broadcasting when that happens.
	const FVector HitCenter = Area->Center;
	const FGameplayTag AttackSourceOverride = Area->AttackSourceOverride;
	const uint32 CurrentRevision = AreaRevision;
	for (const TWeakObjectPtr<AActor>& Actor : NewHits)
	{
		if (Actor.IsValid())
		{
			LastHitCenter = HitCenter;
			OnAreaHit.Broadcast(Actor.Get(), AttackSourceOverride);
		}
		if (AreaRevision != CurrentRevision)
		{
			break;
		}
	}
}

void UTerAttackAreaComponent::EndArea(UAnimNotifyState* Source)
{
	const int32 Removed = Source
		? Areas.RemoveAll([Source](const FArea& Area) { return Area.Source.Get() == Source; })
		: Areas.Num();
	if (!Source)
	{
		Areas.Reset();
	}
	if (Removed > 0)
	{
		++AreaRevision;
	}
}

void UTerAttackAreaComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EndArea();
	Super::EndPlay(EndPlayReason);
}
