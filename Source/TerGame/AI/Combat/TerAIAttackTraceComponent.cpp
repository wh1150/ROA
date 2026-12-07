#include "AI/Combat/TerAIAttackTraceComponent.h"

#include "AI/Combat/TerAIAnimNotifyState_AttackTrace.h"
#include "AI/Combat/TerAIAttackTraceData.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Animation/AnimNotifyLibrary.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Combat/TerJustDodgeDetector.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace AIAttackTraceComponentPrivate
{
	const FName EnemyAttackProfile(TEXT("EnemyAttack"));
	const FName ChargeLoopHitId(TEXT("ChargeLoop"));
	constexpr float AnimationSampleInterval = 1.0f / 120.0f;
}

UAIAttackTraceComponent::UAIAttackTraceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAIAttackTraceComponent::SetTraceMesh(USceneComponent* InTraceMesh)
{
	TraceMesh = InTraceMesh;
	EndAttack();
}

void UAIAttackTraceComponent::BeginAttack()
{
	if (!bAnimationTickOptionSaved)
	{
		if (USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(TraceMesh.Get()))
		{
			SavedAnimationMesh = Mesh;
			SavedAnimationTickOption = Mesh->VisibilityBasedAnimTickOption;
			bAnimationTickOptionSaved = true;
			// Offscreen sockets must follow the attack pose before the first trace notify.
			Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
	}
	bAttackEnabled = true;
	ResetTrace();
}

void UAIAttackTraceComponent::EndAttack()
{
	bAttackEnabled = false;
	RestoreAnimationTickOption();
	ResetTrace();
}

void UAIAttackTraceComponent::RestoreAnimationTickOption()
{
	if (bAnimationTickOptionSaved)
	{
		if (USkeletalMeshComponent* Mesh = SavedAnimationMesh.Get())
		{
			Mesh->VisibilityBasedAnimTickOption = SavedAnimationTickOption;
		}
		SavedAnimationMesh = nullptr;
		bAnimationTickOptionSaved = false;
	}
}

USceneComponent* UAIAttackTraceComponent::ResolveTraceMesh(const UAIAttackTraceData* InTraceData) const
{
	if (InTraceData->MeshComponentName.IsNone())
	{
		return TraceMesh.Get();
	}
	if (AActor* Owner = GetOwner())
	{
		TInlineComponentArray<USceneComponent*> Components(Owner);
		for (USceneComponent* Component : Components)
		{
			if (Component->GetFName() == InTraceData->MeshComponentName)
			{
				return Component;
			}
		}
	}
	return nullptr;
}

bool UAIAttackTraceComponent::GetTracePositions(const FActiveTracePart& Part, FVector& Base, FVector& Tip,
	FQuat& Rotation) const
{
	USceneComponent* Mesh = ActiveTraceMesh.Get();
	if (!Mesh || !TraceData)
	{
		return false;
	}
	const FAIAttackTracePart& Definition = Part.Definition;
	const FTransform BaseTransform = PoseSampler.IsInitialized()
		? PoseSampler.GetSocketTransform(Part.BaseSocketIndex) : Mesh->GetSocketTransform(Definition.BaseSocket, RTS_World);
	Base = BaseTransform.TransformPosition(Definition.BaseOffset + BaseOffset);
	Rotation = Definition.Shape == EAIAttackTraceShape::Box
		? (BaseTransform.GetRotation() * Definition.BoxRotation.Quaternion()).GetNormalized() : FQuat::Identity;
	if (Definition.Shape == EAIAttackTraceShape::Sector)
	{
		const AActor* Owner = Mesh->GetOwner();
		Rotation = FRotator(0.0, Owner ? Owner->GetActorRotation().Yaw : Mesh->GetComponentRotation().Yaw, 0.0).Quaternion();
	}
	if (Definition.GetQueryCount() == 1)
	{
		Tip = Base;
	}
	else
	{
		const FTransform TipTransform = PoseSampler.IsInitialized()
			? PoseSampler.GetSocketTransform(Part.TipSocketIndex)
			: (Definition.BaseSocket == Definition.TipSocket ? BaseTransform : Mesh->GetSocketTransform(Definition.TipSocket, RTS_World));
		Tip = TipTransform.TransformPosition(Definition.TipOffset + TipOffset);
	}
	return !Base.ContainsNaN() && !Tip.ContainsNaN() && !Rotation.ContainsNaN();
}

bool UAIAttackTraceComponent::StartTrace(UAIAttackTraceData* InTraceData, UAnimNotifyState* Source,
	FName HitId, const FVector& InBaseOffset, const FVector& InTipOffset,
	float InRehitInterval, FGameplayTag InReactionStageOverride)
{
	UWorld* World = GetWorld();
	if (!bAttackEnabled || bTracing || !World || !World->IsGameWorld() || !InTraceData ||
		!InTraceData->IsTraceConfigurationValid() || InBaseOffset.ContainsNaN() || InTipOffset.ContainsNaN())
	{
		return false;
	}
	TraceData = InTraceData;
	ActiveTraceMesh = ResolveTraceMesh(InTraceData);
	USceneComponent* Mesh = ActiveTraceMesh.Get();
	if (!Mesh)
	{
		ResetTrace();
		return false;
	}
	BaseOffset = InBaseOffset;
	TipOffset = InTipOffset;
	ActiveParts.Reset();
	ActiveParts.Reserve(InTraceData->Parts.Num());
	PreviousPoints.Reset();
	Mesh->UpdateComponentToWorld();
	int32 SocketIndex = 0;
	for (const FAIAttackTracePart& Definition : InTraceData->Parts)
	{
		if (!Mesh->DoesSocketExist(Definition.BaseSocket) || (Definition.Shape == EAIAttackTraceShape::Sphere &&
			Definition.SampleCount > 1 && Definition.BaseSocket != Definition.TipSocket && !Mesh->DoesSocketExist(Definition.TipSocket)))
		{
			ResetTrace();
			return false;
		}
		FActiveTracePart& Part = ActiveParts.AddDefaulted_GetRef();
		Part.Definition = Definition;
		Part.Shape = Definition.Shape == EAIAttackTraceShape::Box ? FCollisionShape::MakeBox(Definition.BoxHalfExtent)
			: FCollisionShape::MakeSphere(Definition.Shape == EAIAttackTraceShape::Sector ? Definition.SectorRadius : Definition.TraceRadius);
		Part.FirstSample = PreviousPoints.Num();
		Part.BaseSocketIndex = SocketIndex++;
		Part.TipSocketIndex = Definition.GetQueryCount() > 1 ? SocketIndex++ : Part.BaseSocketIndex;
		FVector Base, Tip;
		FQuat Rotation;
		if (!GetTracePositions(Part, Base, Tip, Rotation))
		{
			ResetTrace();
			return false;
		}
		const int32 SampleCount = Definition.GetQueryCount();
		for (int32 Index = 0; Index < SampleCount; ++Index)
		{
			const float Alpha = SampleCount > 1 ? float(Index) / (SampleCount - 1) : 0.0f;
			PreviousPoints.Add(FMath::Lerp(Base, Tip, Alpha));
		}
	}
	HitActors.Reset();
	RehitInterval = FMath::IsFinite(InRehitInterval) ? FMath::Max(0.0f, InRehitInterval) : 0.0f;
	ActiveSource = Source;
	ActiveHitId = HitId;
	ActiveReactionStageOverride = InReactionStageOverride;
	const UAIAnimNotifyState_AttackTrace* TraceNotify = Cast<UAIAnimNotifyState_AttackTrace>(Source);
	ActiveAttackTag = TraceNotify ? TraceNotify->AttackTag : FGameplayTag();
	ActiveHitVFX = TraceNotify ? TraceNotify->HitVFX : FTerHitVFXRequest();
	ActiveDamageOverride = TraceNotify && TraceNotify->bOverrideDamage ? TOptional<float>(TraceNotify->DamageOverride) : TOptional<float>();
	ActivePoiseDamageOverride = TraceNotify && TraceNotify->bOverridePoiseDamage
		? TOptional<float>(TraceNotify->PoiseDamageOverride) : TOptional<float>();
	bTracing = true;
	const uint32 CurrentRevision = ++TraceRevision;
	OnTraceWindowChanged.Broadcast(true);
	if (bAttackEnabled && bTracing && TraceRevision == CurrentRevision)
	{
		// Check initial overlaps even when the whole window falls within one animation tick.
		UpdateTrace(Source);
	}
	return bAttackEnabled && bTracing && TraceRevision == CurrentRevision;
}

bool UAIAttackTraceComponent::StartTraceFromNotify(UAIAnimNotifyState_AttackTrace* Source,
	USkeletalMeshComponent* AnimationMesh, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (!bAttackEnabled || bTracing || !Source || !Source->TraceData ||
		!Source->TraceData->IsTraceConfigurationValid() || !AnimationMesh)
	{
		return false;
	}
	TArray<FName, TInlineAllocator<32>> SocketNames;
	for (const FAIAttackTracePart& Part : Source->TraceData->Parts)
	{
		SocketNames.Add(Part.BaseSocket);
		if (Part.GetQueryCount() > 1) { SocketNames.Add(Part.TipSocket); }
	}
	AnimationMesh->UpdateComponentToWorld();
	if (!PoseSampler.Initialize(AnimationMesh, ResolveTraceMesh(Source->TraceData), Animation, EventReference, SocketNames))
	{
		return false;
	}
	LastSampleTime = PoseSampler.GetStartTime();
	NextSampleIndex = 1;
	PreviousAnimationMeshTransform = AnimationMesh->GetComponentTransform();
	if (!StartTrace(Source->TraceData, Source, Source->HitId, Source->BaseOffset, Source->TipOffset,
		Source->RehitInterval, Source->ReactionStageOverride))
	{
		if (!bTracing) { PoseSampler.Reset(); }
		return false;
	}
	UpdateTraceFromNotify(Source, AnimationMesh, Animation, EventReference);
	return bTracing && ActiveSource.Get() == Source && PoseSampler.MatchesNotify(EventReference);
}

void UAIAttackTraceComponent::UpdateTraceFromNotify(UAIAnimNotifyState_AttackTrace* Source, USkeletalMeshComponent* AnimationMesh, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (!bAttackEnabled || !bTracing || ActiveSource.Get() != Source || !PoseSampler.MatchesNotify(EventReference))
	{
		return;
	}
	float AnimationTime;
	if (!PoseSampler.GetAnimationTime(EventReference, AnimationTime))
	{
		ResetTrace();
		return;
	}
	const float StartTime = PoseSampler.GetStartTime();
	if (ActiveHitId == AIAttackTraceComponentPrivate::ChargeLoopHitId && AnimationTime >= StartTime - AIAttackTraceComponentPrivate::AnimationSampleInterval &&
		AnimationTime < LastSampleTime - UE_KINDA_SMALL_NUMBER)
	{
		// A queued notify can stay active across the section boundary without a new NotifyBegin.
		if (LastSampleTime > StartTime)
		{
			ResetTrace();
			StartTraceFromNotify(Source, AnimationMesh, Animation, EventReference);
		}
		return;
	}
	SampleTraceUntil(AnimationTime, AnimationTime >= PoseSampler.GetEndTime());
}

void UAIAttackTraceComponent::EndTraceFromNotify(UAnimNotifyState* Source, const FAnimNotifyEventReference& EventReference)
{
	if (!bTracing || ActiveSource.Get() != Source || !PoseSampler.MatchesNotify(EventReference))
	{
		return;
	}
	const uint32 CurrentRevision = TraceRevision;
	if (UAnimNotifyLibrary::NotifyStateReachedEnd(EventReference))
	{
		SampleTraceUntil(PoseSampler.GetEndTime(), true);
	}
	if (bTracing && TraceRevision == CurrentRevision)
	{
		ResetTrace();
	}
}

void UAIAttackTraceComponent::SampleTraceUntil(float AnimationTime, bool bIncludeEnd)
{
	USkeletalMeshComponent* Mesh = PoseSampler.GetAnimationMesh();
	if (!Mesh || !FMath::IsFinite(AnimationTime) || AnimationTime < LastSampleTime - UE_KINDA_SMALL_NUMBER)
	{
		ResetTrace();
		return;
	}
	Mesh->UpdateComponentToWorld();
	const float TargetTime = FMath::Clamp(AnimationTime, PoseSampler.GetStartTime(), PoseSampler.GetEndTime());
	const float RangeStart = LastSampleTime;
	const float RangeLength = TargetTime - RangeStart;
	const FTransform StartTransform = PreviousAnimationMeshTransform;
	const FTransform EndTransform = Mesh->GetComponentTransform();
	const uint32 CurrentRevision = TraceRevision;
	DodgeDetectorsHitThisUpdate.Reset();
	const auto SampleAt = [&](float Time)
	{
		const float Alpha = RangeLength > UE_SMALL_NUMBER ? FMath::Clamp((Time - RangeStart) / RangeLength, 0.0f, 1.0f) : 1.0f;
		FTransform SampleTransform;
		SampleTransform.Blend(StartTransform, EndTransform, Alpha);
		if (!PoseSampler.Evaluate(Time, SampleTransform))
		{
			ResetTrace();
			return false;
		}
		LastSampleTime = Time;
		PreviousAnimationMeshTransform = SampleTransform;
		SweepTrace();
		return bTracing && TraceRevision == CurrentRevision;
	};
	float NextTime = PoseSampler.GetStartTime() + NextSampleIndex * AIAttackTraceComponentPrivate::AnimationSampleInterval;
	while (NextTime <= TargetTime)
	{
		++NextSampleIndex;
		if (!SampleAt(NextTime)) { return; }
		NextTime = PoseSampler.GetStartTime() + NextSampleIndex * AIAttackTraceComponentPrivate::AnimationSampleInterval;
	}
	if (bIncludeEnd && TargetTime > LastSampleTime)
	{
		SampleAt(TargetTime);
	}
}

void UAIAttackTraceComponent::UpdateTrace(UAnimNotifyState* Source)
{
	if (!bAttackEnabled || !bTracing || ActiveSource.Get() != Source)
	{
		return;
	}
	DodgeDetectorsHitThisUpdate.Reset();
	SweepTrace();
}

void UAIAttackTraceComponent::SweepTrace()
{
	UWorld* World = GetWorld();
	USceneComponent* Mesh = ActiveTraceMesh.Get();
	if (!World || !World->IsGameWorld() || !Mesh || !TraceData)
	{
		ResetTrace();
		return;
	}
	TArray<FVector, TInlineAllocator<32>> CurrentPoints;
	CurrentPoints.SetNum(PreviousPoints.Num());
	TArray<FHitResult, TInlineAllocator<8>> NewHits;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AIAttackTrace), false, GetOwner());
	QueryParams.bFindInitialOverlaps = true;
	if (AActor* MeshOwner = Mesh->GetOwner())
	{
		QueryParams.AddIgnoredActor(MeshOwner);
	}
	Mesh->UpdateComponentToWorld();
	const double Now = World->GetTimeSeconds();
	for (const FActiveTracePart& Part : ActiveParts)
	{
		FVector Base, Tip;
		FQuat Rotation;
		if (!GetTracePositions(Part, Base, Tip, Rotation))
		{
			ResetTrace();
			return;
		}
		const int32 SampleCount = Part.Definition.GetQueryCount();
		for (int32 SampleIndex = 0; SampleIndex < SampleCount; ++SampleIndex)
		{
			const int32 Index = Part.FirstSample + SampleIndex;
			const float Alpha = SampleCount > 1 ? float(SampleIndex) / (SampleCount - 1) : 0.0f;
			CurrentPoints[Index] = FMath::Lerp(Base, Tip, Alpha);
			SweepHits.Reset();
			// The return value only reports blocking hits; overlap-only results still matter.
			World->SweepMultiByProfile(SweepHits, PreviousPoints[Index], CurrentPoints[Index], Rotation,
				AIAttackTraceComponentPrivate::EnemyAttackProfile, Part.Shape, QueryParams);
			for (const FHitResult& Hit : SweepHits)
			{
				AActor* Actor = Hit.GetActor();
				if (Part.Definition.Shape == EAIAttackTraceShape::Sector &&
					!Part.Definition.IsHitInSector(CurrentPoints[Index], Rotation, Hit))
				{
					continue;
				}
				const double* LastHit = IsValid(Actor) ? HitActors.Find(Actor) : nullptr;
				if (IsValid(Actor) && Actor != GetOwner()
					&& (!LastHit || (RehitInterval > 0.0f && Now - *LastHit >= RehitInterval)))
				{
					if (Actor->IsA<ATerJustDodgeDetector>())
					{
						// Subsamples share this list; a later notify update may detect a new dodge.
						if (DodgeDetectorsHitThisUpdate.Contains(Actor))
						{
							continue;
						}
						DodgeDetectorsHitThisUpdate.Add(Actor);
					}
					else
					{
						HitActors.Add(Actor, Now);
					}
					NewHits.Add(Hit);
				}
			}
#if ENABLE_DRAW_DEBUG
			if (bShowDebug)
			{
				if (Part.Definition.Shape == EAIAttackTraceShape::Box)
				{
					DrawDebugBox(World, CurrentPoints[Index], Part.Definition.BoxHalfExtent, Rotation, FColor::Green, false, 0.1f);
					DrawDebugLine(World, PreviousPoints[Index], CurrentPoints[Index], FColor::Green, false, 0.1f);
				}
				else if (Part.Definition.Shape == EAIAttackTraceShape::Sector)
				{
					Part.Definition.DrawDebugSector(World, CurrentPoints[Index], Rotation, FColor::Green, 0.1f);
				}
				else
				{
					const FVector Delta = CurrentPoints[Index] - PreviousPoints[Index];
					DrawDebugCapsule(World, (CurrentPoints[Index] + PreviousPoints[Index]) * 0.5f,
						Delta.Size() * 0.5f + Part.Definition.TraceRadius, Part.Definition.TraceRadius,
						FQuat::FindBetweenNormals(FVector::UpVector, Delta.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)),
						FColor::Green, false, 0.1f);
				}
			}
#endif
		}
	}
	PreviousPoints = MoveTemp(CurrentPoints);
	const uint32 CurrentRevision = TraceRevision;
	const FName CurrentHitId = ActiveHitId;
	const bool bCanBeGuarded = TraceData->bCanBeGuarded;
	const FGameplayTag ReactionStageOverride = ActiveReactionStageOverride;
	for (const FHitResult& Hit : NewHits)
	{
		OnTraceHit.Broadcast(Hit, CurrentHitId, bCanBeGuarded, ReactionStageOverride);
		if (TraceRevision != CurrentRevision)
		{
			break;
		}
	}
}

void UAIAttackTraceComponent::EndTrace(UAnimNotifyState* Source)
{
	if (!bTracing || ActiveSource.Get() != Source)
	{
		return;
	}
	const uint32 CurrentRevision = TraceRevision;
	UpdateTrace(Source);
	if (bTracing && TraceRevision == CurrentRevision)
	{
		ResetTrace();
	}
}

void UAIAttackTraceComponent::ResetTrace()
{
	const bool bWasTracing = bTracing;
	bTracing = false;
	ActiveSource = nullptr;
	ActiveTraceMesh = nullptr;
	TraceData = nullptr;
	ActiveHitId = NAME_None;
	ActiveReactionStageOverride = FGameplayTag();
	ActiveAttackTag = FGameplayTag();
	ActiveDamageOverride.Reset();
	ActivePoiseDamageOverride.Reset();
	ActiveHitVFX = FTerHitVFXRequest();
	BaseOffset = FVector::ZeroVector;
	TipOffset = FVector::ZeroVector;
	ActiveParts.Reset();
	PreviousPoints.Reset();
	SweepHits.Reset();
	HitActors.Reset();
	DodgeDetectorsHitThisUpdate.Reset();
	PoseSampler.Reset();
	PreviousAnimationMeshTransform = FTransform::Identity;
	LastSampleTime = 0.0f;
	NextSampleIndex = 1;
	RehitInterval = 0.0f;
	++TraceRevision;
	if (bWasTracing)
	{
		OnTraceWindowChanged.Broadcast(false);
	}
}

void UAIAttackTraceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EndAttack();
	Super::EndPlay(EndPlayReason);
}
