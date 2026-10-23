#include "TerAttackTraceComponent.h"

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Combat/Component/TerAttackSoundComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TerAttackTraceData.h"

namespace TerAttackTraceComponentPrivate
{
	const FName PlayerAttackProfile(TEXT("PlayerAttack"));
}

#if !UE_BUILD_SHIPPING
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Component/TerPlayerDebugComponent.h"
#endif

UTerAttackTraceComponent::UTerAttackTraceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerAttackTraceComponent::SetWeaponMesh(USceneComponent* InWeaponMesh)
{
	if (!WeaponMesh.IsStale() && WeaponMesh.Get() == InWeaponMesh)
	{
		return;
	}

#if !UE_BUILD_SHIPPING
	if (bTracing)
	{
		RecordTraceDebug(TEXT("Aborted: weapon mesh reset"));
	}
#endif
	ResetTrace();
	WeaponMesh = InWeaponMesh;
}

void UTerAttackTraceComponent::ResetDebugHitCounts()
{
#if !UE_BUILD_SHIPPING
	DebugHitCount = 0;
	DebugDuplicateHitCount = 0;
	DebugTraceResult = TEXT("Waiting for trace");
#endif
}

USceneComponent* UTerAttackTraceComponent::GetWeaponMesh() const
{
	return WeaponMesh.Get();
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

bool UTerAttackTraceComponent::StartTrace(const FTerAttackTraceRequest& Request)
{
	if (!Request.TraceData || Request.TraceData->BaseSocket.IsNone() || Request.TraceData->TipSocket.IsNone() ||
		Request.TraceData->BaseSocket == Request.TraceData->TipSocket || Request.TraceData->SampleCount < 2 ||
		!FMath::IsFinite(Request.TraceData->TraceRadius) || Request.TraceData->TraceRadius <= 0.0f)
	{
#if !UE_BUILD_SHIPPING
		FString Reason;
		if (!Request.TraceData)
		{
			Reason = TEXT("TraceData is missing");
		}
		else if (Request.TraceData->BaseSocket.IsNone() || Request.TraceData->TipSocket.IsNone())
		{
			Reason = TEXT("base or tip socket name is empty");
		}
		else if (Request.TraceData->BaseSocket == Request.TraceData->TipSocket)
		{
			Reason = TEXT("base and tip socket names are identical");
		}
		else if (Request.TraceData->SampleCount < 2)
		{
			Reason = TEXT("SampleCount must be at least 2");
		}
		else
		{
			Reason = TEXT("TraceRadius must be finite and positive");
		}
		RecordTraceDebug(TEXT("Start rejected: ") + Reason);
#endif
		return false;
	}
	EndTrace();
	TraceData = Request.TraceData;
	BaseOffset = Request.BaseOffset;
	TipOffset = Request.TipOffset;
	FVector Base, Tip;
	if (!GetBladePositions(Base, Tip))
	{
#if !UE_BUILD_SHIPPING
		RecordTraceDebug(TEXT("Start rejected: ") + GetDebugBladeFailure());
#endif
		ResetTrace();
		return false;
	}
	PreviousPoints.SetNum(TraceData->SampleCount);
	for (int32 Index = 0; Index < PreviousPoints.Num(); ++Index)
	{
		PreviousPoints[Index] = FMath::Lerp(Base, Tip, float(Index) / (PreviousPoints.Num() - 1));
	}
	HitComponents.Reset();
	ActiveSource = Request.Source;
	ActiveReactionStageOverride = Request.ReactionStageOverride;
	ActiveAttackSourceOverride = Request.AttackSourceOverride;
	DamageMultiplier = FMath::IsFinite(Request.DamageMultiplier) ? FMath::Max(0.0f, Request.DamageMultiplier) : 1.0f;
	if (UTerPoiseComponent* Poise = GetOwner()->FindComponentByClass<UTerPoiseComponent>())
	{
		ActivePoise = Poise;
		PoiseHandle = Poise->AddAttackHyperArmor(Request.PoiseMultiplier);
	}
	bTracing = true;
	++TraceRevision;
	AActor* Weapon = WeaponMesh->GetOwner();
	if (UTerAttackSoundComponent* AttackSound = Weapon ? Weapon->FindComponentByClass<UTerAttackSoundComponent>() : nullptr)
	{
		AttackSound->PlaySwingSound(WeaponMesh->GetComponentLocation());
	}
#if !UE_BUILD_SHIPPING
	const UTerComboComponent* Combo = UTerComboComponent::FindActiveCombo(GetOwner());
	if (!Combo || !Combo->IsAttacking() || (GetWorld() && GetWorld()->WorldType == EWorldType::EditorPreview))
	{
		ResetDebugHitCounts();
	}
	RecordTraceDebug(TEXT("Started: ") + TraceData->GetName());
#endif
	OnTraceStarted.Broadcast(Base, Tip);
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
#if !UE_BUILD_SHIPPING
		RecordTraceDebug(TEXT("Aborted: ") + (World ? GetDebugBladeFailure() : FString(TEXT("world is unavailable"))));
#endif
		ResetTrace();
		return;
	}
	CurrentPointsBuffer.SetNum(PreviousPoints.Num());
	TArray<TPair<FHitResult, bool>, TInlineAllocator<8>> NewHits;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerAttackTrace), false, GetOwner());
	QueryParams.AddIgnoredActor(WeaponMesh->GetOwner());
	const FCollisionShape Shape = FCollisionShape::MakeSphere(TraceData->TraceRadius);
#if !UE_BUILD_SHIPPING
	TSet<TWeakObjectPtr<AActor>> DebugDuplicateActors;
#endif
	for (int32 Index = 0; Index < CurrentPointsBuffer.Num(); ++Index)
	{
		CurrentPointsBuffer[Index] = FMath::Lerp(Base, Tip, float(Index) / (CurrentPointsBuffer.Num() - 1));
		if (World->WorldType == EWorldType::EditorPreview)
		{
			continue;
		}
		SweepHits.Reset();
		World->SweepMultiByProfile(SweepHits, PreviousPoints[Index], CurrentPointsBuffer[Index], FQuat::Identity,
			TerAttackTraceComponentPrivate::PlayerAttackProfile, Shape, QueryParams);
		for (const FHitResult& Hit : SweepHits)
		{
			AActor* Actor = Hit.GetActor();
			if (IsValid(Actor) && !HitComponents.Contains(Actor))
			{
				HitComponents.Add(Actor).Add(Hit.GetComponent());
				NewHits.Emplace(Hit, false);
			}
			else if (IsValid(Actor) && !HitComponents.FindChecked(Actor).Contains(Hit.GetComponent()))
			{
				HitComponents.FindChecked(Actor).Add(Hit.GetComponent());
				if (Cast<UAIHurtboxComponent>(Hit.GetComponent()))
				{
					NewHits.Emplace(Hit, true);
				}
			}
#if !UE_BUILD_SHIPPING
			else if (IsValid(Actor) && !DebugDuplicateActors.Contains(Actor))
			{
				DebugDuplicateActors.Add(Actor);
				++DebugDuplicateHitCount;
#if ENABLE_DRAW_DEBUG
				if (DebugSettings.bShowTrace)
				{
					DrawDebugPoint(World, Hit.ImpactPoint, 8.0f, FColor::Orange, false, 0.1f);
					DrawDebugString(World, Hit.ImpactPoint + FVector(0.0, 0.0, 24.0),
						TEXT("Duplicate ignored: ") + Actor->GetName(), nullptr, FColor::Orange, 0.1f);
				}
#endif
			}
#endif
		}
	}
	DrawTraceDebug(Base, Tip, CurrentPointsBuffer);
	Swap(PreviousPoints, CurrentPointsBuffer);
	const uint32 CurrentRevision = TraceRevision;
	const FGameplayTag ReactionStageOverride = ActiveReactionStageOverride;
	const FGameplayTag AttackSourceOverride = ActiveAttackSourceOverride;
	for (const TPair<FHitResult, bool>& Contact : NewHits)
	{
		const FHitResult& Hit = Contact.Key;
		if (Contact.Value)
		{
#if !UE_BUILD_SHIPPING
			const FString ActorName = GetNameSafe(Hit.GetActor());
			RecordTraceDebug(TEXT("Armor contact: ") + ActorName);
#if ENABLE_DRAW_DEBUG
			if (DebugSettings.bShowTrace)
			{
				DrawDebugPoint(World, Hit.ImpactPoint, 12.0f, FColor::Cyan, false, 0.5f);
				DrawDebugString(World, Hit.ImpactPoint + FVector(0.0, 0.0, 12.0),
					TEXT("Armor contact: ") + ActorName, nullptr, FColor::Cyan, 0.5f);
			}
#endif
#endif
			OnArmorTraceHit.Broadcast(Hit, ReactionStageOverride, AttackSourceOverride);
			if (TraceRevision != CurrentRevision)
			{
				break;
			}
			continue;
		}
#if !UE_BUILD_SHIPPING
		++DebugHitCount;
		const FString ActorName = GetNameSafe(Hit.GetActor());
		RecordTraceDebug(TEXT("Hit: ") + ActorName);
#if ENABLE_DRAW_DEBUG
		if (DebugSettings.bShowTrace)
		{
			DrawDebugPoint(World, Hit.ImpactPoint, 12.0f, FColor::Green, false, 0.5f);
			DrawDebugString(World, Hit.ImpactPoint + FVector(0.0, 0.0, 12.0),
				TEXT("Hit: ") + ActorName, nullptr, FColor::Green, 0.5f);
		}
#endif
#endif
		OnTraceHit.Broadcast(Hit, ReactionStageOverride, AttackSourceOverride);
		if (TraceRevision != CurrentRevision)
		{
			break;
		}
	}
}

void UTerAttackTraceComponent::DrawTraceDebug(const FVector& Base, const FVector& Tip,
	const TArray<FVector>& CurrentPoints) const
{
#if ENABLE_DRAW_DEBUG && !UE_BUILD_SHIPPING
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
#if !UE_BUILD_SHIPPING
		RecordTraceDebug(FString::Printf(TEXT("Interval ended; totals: %d hits, %d duplicate exclusions"),
			DebugHitCount, DebugDuplicateHitCount));
#endif
		ResetTrace();
	}
}

#if !UE_BUILD_SHIPPING
FString UTerAttackTraceComponent::GetDebugBladeFailure() const
{
	const USceneComponent* Mesh = WeaponMesh.Get();
	if (!Mesh)
	{
		return TEXT("weapon mesh is missing");
	}
	if (!TraceData)
	{
		return TEXT("TraceData is missing");
	}
	if (!Mesh->DoesSocketExist(TraceData->BaseSocket))
	{
		return TEXT("base socket is missing: ") + TraceData->BaseSocket.ToString();
	}
	if (!Mesh->DoesSocketExist(TraceData->TipSocket))
	{
		return TEXT("tip socket is missing: ") + TraceData->TipSocket.ToString();
	}
	return TEXT("blade positions are invalid");
}

void UTerAttackTraceComponent::RecordTraceDebug(const FString& Result)
{
	DebugTraceResult = Result;
	if (AActor* Owner = GetOwner())
	{
		if (UTerPlayerDebugComponent* Debug = Owner->FindComponentByClass<UTerPlayerDebugComponent>())
		{
			Debug->RecordEvent(TEXT("Trace: ") + Result);
		}
	}
}
#endif

void UTerAttackTraceComponent::ResetTrace()
{
	const bool bWasTracing = bTracing;
	if (UTerPoiseComponent* Poise = ActivePoise.Get())
	{
		Poise->RemoveAttackHyperArmor(PoiseHandle);
	}
	ActivePoise.Reset();
	PoiseHandle = FTerHyperArmorHandle();
	DamageMultiplier = 1.0f;
	ActiveReactionStageOverride = FGameplayTag();
	ActiveAttackSourceOverride = FGameplayTag();
	bTracing = false;
	ActiveSource = nullptr;
	TraceData = nullptr;
	BaseOffset = FVector::ZeroVector;
	TipOffset = FVector::ZeroVector;
	PreviousPoints.Reset();
	CurrentPointsBuffer.Reset();
	SweepHits.Reset();
	HitComponents.Reset();
	++TraceRevision;
	if (bWasTracing)
	{
		OnTraceEnded.Broadcast();
	}
}

void UTerAttackTraceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetTrace();
	Super::EndPlay(EndPlayReason);
}
