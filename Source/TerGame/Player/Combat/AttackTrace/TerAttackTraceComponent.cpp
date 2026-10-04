#include "TerAttackTraceComponent.h"

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TerAttackTraceData.h"

UTerAttackTraceComponent::UTerAttackTraceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerAttackTraceComponent::SetWeaponMesh(USceneComponent* InWeaponMesh)
{
	ResetTrace();
	WeaponMesh = InWeaponMesh;
}

bool UTerAttackTraceComponent::GetBladePositions(FVector& Base, FVector& Tip) const
{
	USceneComponent* Mesh = WeaponMesh.Get();
	if (!Mesh || !TraceData || !Mesh->DoesSocketExist(TraceData->BaseSocket) ||
		!Mesh->DoesSocketExist(TraceData->TipSocket))
	{
		return false;
	}
	// Attached weapons may not have updated their world transform when the notify runs.
	Mesh->UpdateComponentToWorld();
	Base = Mesh->GetSocketTransform(TraceData->BaseSocket, RTS_World).TransformPosition(BaseOffset);
	Tip = Mesh->GetSocketTransform(TraceData->TipSocket, RTS_World).TransformPosition(TipOffset);
	return !Base.ContainsNaN() && !Tip.ContainsNaN();
}

bool UTerAttackTraceComponent::StartTrace(UTerAttackTraceData* InTraceData, UAnimNotifyState* Source,
	const FVector& InBaseOffset, const FVector& InTipOffset)
{
	if (bTracing || !InTraceData || InTraceData->BaseSocket.IsNone() || InTraceData->TipSocket.IsNone() ||
		InTraceData->BaseSocket == InTraceData->TipSocket || InTraceData->SampleCount < 2 ||
		!FMath::IsFinite(InTraceData->TraceRadius) || InTraceData->TraceRadius <= 0.0f)
	{
		return false;
	}
	TraceData = InTraceData;
	BaseOffset = InBaseOffset;
	TipOffset = InTipOffset;
	FVector Base, Tip;
	if (!GetBladePositions(Base, Tip))
	{
		ResetTrace();
		return false;
	}
	PreviousPoints.SetNum(TraceData->SampleCount);
	for (int32 Index = 0; Index < PreviousPoints.Num(); ++Index)
	{
		PreviousPoints[Index] = FMath::Lerp(Base, Tip, float(Index) / (PreviousPoints.Num() - 1));
	}
	HitActors.Reset();
	ActiveSource = Source;
	bTracing = true;
	++TraceRevision;
	return true;
}

void UTerAttackTraceComponent::UpdateTrace(UAnimNotifyState* Source)
{
	if (!bTracing || ActiveSource.Get() != Source)
	{
		return;
	}
	FVector Base, Tip;
	UWorld* World = GetWorld();
	if (!World || !GetBladePositions(Base, Tip))
	{
		ResetTrace();
		return;
	}
	TArray<FVector> CurrentPoints;
	CurrentPoints.SetNum(PreviousPoints.Num());
	TArray<FHitResult> NewHits;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerAttackTrace), false, GetOwner());
	QueryParams.AddIgnoredActor(WeaponMesh->GetOwner());
	const FCollisionShape Shape = FCollisionShape::MakeSphere(TraceData->TraceRadius);
	for (int32 Index = 0; Index < CurrentPoints.Num(); ++Index)
	{
		CurrentPoints[Index] = FMath::Lerp(Base, Tip, float(Index) / (CurrentPoints.Num() - 1));
		if (World->WorldType == EWorldType::EditorPreview)
		{
			continue;
		}
		TArray<FHitResult> Hits;
		World->SweepMultiByChannel(Hits, PreviousPoints[Index], CurrentPoints[Index], FQuat::Identity,
			TraceData->TraceChannel, Shape, QueryParams);
		for (const FHitResult& Hit : Hits)
		{
			AActor* Actor = Hit.GetActor();
			if (IsValid(Actor) && !HitActors.Contains(Actor))
			{
				HitActors.Add(Actor);
				NewHits.Add(Hit);
			}
		}
	}
	DrawTraceDebug(Base, Tip, CurrentPoints);
	PreviousPoints = MoveTemp(CurrentPoints);
	const uint32 CurrentRevision = TraceRevision;
	for (const FHitResult& Hit : NewHits)
	{
		OnTraceHit.Broadcast(Hit);
		if (TraceRevision != CurrentRevision)
		{
			break;
		}
	}
}

void UTerAttackTraceComponent::DrawTraceDebug(const FVector& Base, const FVector& Tip,
	const TArray<FVector>& CurrentPoints) const
{
#if ENABLE_DRAW_DEBUG
	if (!DebugSettings.bShowTrace)
	{
		return;
	}
	UWorld* World = GetWorld();
	constexpr float Lifetime = 0.1f;
	for (int32 Index = 0; Index < CurrentPoints.Num(); ++Index)
	{
		const FVector Delta = CurrentPoints[Index] - PreviousPoints[Index];
		DrawDebugCapsule(World, (CurrentPoints[Index] + PreviousPoints[Index]) * 0.5f,
			Delta.Size() * 0.5f + TraceData->TraceRadius, TraceData->TraceRadius,
			FQuat::FindBetweenNormals(FVector::UpVector, Delta.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)),
			FColor::Green, false, Lifetime);
	}
	const int32 Detail = FMath::Clamp(DebugSettings.SurfaceDetail, 1, 32);
	TArray<FVector> Vertices;
	TArray<int32> Indices;
	for (int32 Index = 0; Index <= Detail; ++Index)
	{
		const float Alpha = float(Index) / Detail;
		const FVector SurfaceBase = FMath::Lerp(PreviousPoints[0], Base, Alpha);
		const FVector SurfaceTip = FMath::Lerp(PreviousPoints.Last(), Tip, Alpha);
		Vertices.Add(SurfaceBase);
		Vertices.Add(SurfaceTip);
		DrawDebugLine(World, SurfaceBase, SurfaceTip, FColor::Cyan, false, Lifetime);
		if (Index < Detail)
		{
			const int32 Vertex = Index * 2;
			Indices.Append({Vertex, Vertex + 1, Vertex + 2, Vertex + 1, Vertex + 3, Vertex + 2});
		}
	}
	DrawDebugMesh(World, Vertices, Indices, FColor(0, 160, 255, 80), false, Lifetime);
#endif
}

void UTerAttackTraceComponent::EndTrace(UAnimNotifyState* Source)
{
	if (bTracing && (!Source || ActiveSource.Get() == Source))
	{
		ResetTrace();
	}
}

void UTerAttackTraceComponent::ResetTrace()
{
	bTracing = false;
	ActiveSource = nullptr;
	TraceData = nullptr;
	BaseOffset = FVector::ZeroVector;
	TipOffset = FVector::ZeroVector;
	PreviousPoints.Reset();
	HitActors.Reset();
	++TraceRevision;
}

void UTerAttackTraceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetTrace();
	Super::EndPlay(EndPlayReason);
}
