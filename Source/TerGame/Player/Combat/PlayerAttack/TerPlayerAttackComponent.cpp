#include "TerPlayerAttackComponent.h"

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifyLibrary.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "BonePose.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Combat/Component/TerAttackSoundComponent.h"
#include "Components/SceneComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Actor.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/Combat/AttackTrace/TerAttackTraceData.h"
#include "Math/RotationMatrix.h"
#include "TimerManager.h"
#include "VFX/BulletTime/TerBulletTimeNiagaraComponent.h"
#include "VFX/Hit/TerHitVFXComponent.h"
#include "VFX/Hit/TerAttackVFXProfile.h"
#include "GameFramework/Pawn.h"

namespace TerPlayerAttackComponentPrivate
{
	const FName PlayerAttackProfile(TEXT("PlayerAttack"));
	constexpr float AnimationSampleInterval = 1.0f / 120.0f;
	const FName ScratchLengthParameter(TEXT("User.ScratchLength"));
	const FName ScratchContactParameter(TEXT("User.ContactActive"));
}

#if !UE_BUILD_SHIPPING
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Component/TerPlayerDebugComponent.h"
#endif

UTerPlayerAttackComponent::UTerPlayerAttackComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerPlayerAttackComponent::SetWeaponMesh(USceneComponent* InWeaponMesh)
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

void UTerPlayerAttackComponent::ResetDebugHitCounts()
{
#if !UE_BUILD_SHIPPING
	DebugHitCount = 0;
	DebugDuplicateHitCount = 0;
	DebugTraceResult = TEXT("Waiting for trace");
#endif
}

USceneComponent* UTerPlayerAttackComponent::GetWeaponMesh() const
{
	return WeaponMesh.Get();
}

bool UTerPlayerAttackComponent::GetBladePositions(FVector& Base, FVector& Tip) const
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

bool UTerPlayerAttackComponent::MatchesNotify(UAnimNotifyState* Source, const FAnimNotifyEventReference& EventReference) const
{
	const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	return bTracing && ActiveSource.Get() == Source && NotifyInstanceId == EventReference.GetNotifyInstanceID() &&
		MontageInstanceId == (Context ? Context->MontageInstanceID : INDEX_NONE);
}

bool UTerPlayerAttackComponent::StartTrace(const FTerPlayerAttackRequest& Request)
{
	const bool bWeaponTrace = Request.Shape == ETerPlayerAttackShape::WeaponTrace;
	if (!bWeaponTrace && (!GetOwner() || !IsValid(Request.AnimationMesh) || Request.AreaTransform.ContainsNaN() ||
		(Request.Shape == ETerPlayerAttackShape::Box && (Request.BoxSize.ContainsNaN() || Request.BoxSize.GetMin() <= 0.0)) ||
		(Request.Shape == ETerPlayerAttackShape::Sphere && (!FMath::IsFinite(Request.SphereRadius) || Request.SphereRadius <= 0.0f))))
	{
		return false;
	}
	if (bWeaponTrace && (!Request.TraceData || Request.TraceData->BaseSocket.IsNone() || Request.TraceData->TipSocket.IsNone() ||
		Request.TraceData->BaseSocket == Request.TraceData->TipSocket || Request.TraceData->SampleCount < 2 ||
		!FMath::IsFinite(Request.TraceData->TraceRadius) || Request.TraceData->TraceRadius <= 0.0f))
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
	AttackShape = Request.Shape;
	TraceData = Request.TraceData;
	BaseOffset = Request.BaseOffset;
	TipOffset = Request.TipOffset;
	FVector Base, Tip, PresentationBase, PresentationTip;
	if (bWeaponTrace)
	{
		if (!GetBladePositions(Base, Tip))
		{
#if !UE_BUILD_SHIPPING
			RecordTraceDebug(TEXT("Start rejected: ") + GetDebugBladeFailure());
#endif
			ResetTrace();
			return false;
		}
		PresentationBase = Base;
		PresentationTip = Tip;
		if (!BladeSampler.Initialize(Request.AnimationMesh, WeaponMesh.Get(), Request.Animation, Request.EventReference,
				TraceData->BaseSocket, TraceData->TipSocket, BaseOffset, TipOffset) ||
			!BladeSampler.Evaluate(BladeSampler.GetStartTime(), Base, Tip))
		{
#if !UE_BUILD_SHIPPING
			RecordTraceDebug(TEXT("Start rejected: animation pose or weapon attachment cannot be sampled"));
#endif
			ResetTrace();
			return false;
		}
		PreviousPoints.SetNum(TraceData->SampleCount);
		for (int32 Index = 0; Index < PreviousPoints.Num(); ++Index)
		{
			PreviousPoints[Index] = FMath::Lerp(Base, Tip, float(Index) / (PreviousPoints.Num() - 1));
		}
	}
	else
	{
		AreaMesh = Request.AnimationMesh;
		LocalAreaTransform = Request.AreaTransform;
		AreaBoxSize = Request.BoxSize;
		AreaSphereRadius = Request.SphereRadius;
		PreviousAreaTransform = LocalAreaTransform * AreaMesh->GetComponentTransform();
		Base = Tip = PresentationBase = PresentationTip = PreviousAreaTransform.GetLocation();
	}
	NotifyInstanceId = Request.EventReference.GetNotifyInstanceID();
	if (const auto* Context = Request.EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>())
	{
		MontageInstanceId = Context->MontageInstanceID;
	}
	HitComponents.Reset();
	ActiveSource = Request.Source;
	ActiveReactionStageOverride = Request.ReactionStageOverride;
	ActiveHitStopOverride = Request.HitStopOverride;
	ActiveHitVFX = Request.HitVFX;
	ActiveHitVFX.bAlignAttackEffectToWeaponTrace = bWeaponTrace;
	AActor* Weapon = WeaponMesh.IsValid() ? WeaponMesh->GetOwner() : nullptr;
	const UTerHitVFXComponent* WeaponVFX = UTerHitVFXComponent::Find(Weapon);
	ActiveHitVFX.DefaultProfile = WeaponVFX && WeaponVFX->Profile
		? WeaponVFX->Profile.Get() : DefaultAttackVFXProfile.Get();
	if (const FTerHitVFXEntry* Effect = ActiveHitVFX.ResolveEffect())
	{
		ActiveHitVFXSettings = *Effect;
	}
	ActiveScarMaterial = Request.ScarMaterial;
	bScarSuppressed = !bWeaponTrace || Request.bSuppressScar;
	DamageMultiplier = FMath::IsFinite(Request.DamageMultiplier) ? FMath::Max(0.0f, Request.DamageMultiplier) : 1.0f;
	if (UTerPoiseComponent* Poise = GetOwner()->FindComponentByClass<UTerPoiseComponent>())
	{
		ActivePoise = Poise;
		PoiseHandle = Poise->AddAttackHyperArmor(Request.PoiseMultiplier);
	}
	bTracing = true;
	++TraceRevision;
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
	RecordTraceDebug(TEXT("Started: ") + (bWeaponTrace ? TraceData->GetName() : UEnum::GetValueAsString(AttackShape)));
#endif
	// Presentation listeners use the currently displayed weapon, rather than the sampled past pose.
	const uint32 Revision = TraceRevision;
	OnTraceStarted.Broadcast(PresentationBase, PresentationTip);
	if (TraceRevision == Revision)
	{
		if (bWeaponTrace) OnBladeSampled.Broadcast(Base, Tip);
		else SweepArea();
	}
	return true;
}

void UTerPlayerAttackComponent::UpdateTrace(UAnimNotifyState* Source, const FAnimNotifyEventReference& EventReference)
{
	if (!MatchesNotify(Source, EventReference))
	{
		return;
	}
	if (AttackShape != ETerPlayerAttackShape::WeaponTrace)
	{
		SweepArea();
		return;
	}
	float AnimationTime;
	if (!BladeSampler.GetAnimationTime(EventReference, AnimationTime))
	{
		EndTrace(Source);
		return;
	}
	SampleTraceUntil(AnimationTime, AnimationTime >= BladeSampler.GetEndTime());
}

void UTerPlayerAttackComponent::SampleTraceUntil(float AnimationTime, bool bIncludeEnd)
{
	const uint32 Revision = TraceRevision;
	const ETerBladeSampleResult Result = BladeSampler.SampleUntil(AnimationTime, bIncludeEnd,
		TerPlayerAttackComponentPrivate::AnimationSampleInterval,
		[this, Revision](const FVector& Base, const FVector& Tip, float)
		{
			SweepBlade(Base, Tip);
			return TraceRevision == Revision;
		});
	if (TraceRevision == Revision)
	{
		FlushScratchContacts();
	}
	if (Result == ETerBladeSampleResult::Discontinuous || Result == ETerBladeSampleResult::Failed)
	{
		EndTrace();
	}
}

void UTerPlayerAttackComponent::SweepBlade(const FVector& Base, const FVector& Tip)
{
	UWorld* World = GetWorld();
	if (!World || !WeaponMesh.IsValid())
	{
#if !UE_BUILD_SHIPPING
		RecordTraceDebug(TEXT("Aborted: ") + (World ? GetDebugBladeFailure() : FString(TEXT("world is unavailable"))));
#endif
		ResetTrace();
		return;
	}
	CurrentPointsBuffer.SetNum(PreviousPoints.Num());
	SweepHits.Reset();
	ScratchHitSampleIndices.Reset();
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerPlayerAttack), false, GetOwner());
	QueryParams.bReturnPhysicalMaterial = true;
	QueryParams.AddIgnoredActor(WeaponMesh->GetOwner());
	const FCollisionShape Shape = FCollisionShape::MakeSphere(TraceData->TraceRadius);
	for (int32 Index = 0; Index < CurrentPointsBuffer.Num(); ++Index)
	{
		CurrentPointsBuffer[Index] = FMath::Lerp(Base, Tip, float(Index) / (CurrentPointsBuffer.Num() - 1));
		if (World->WorldType == EWorldType::EditorPreview) continue;
		SampleHits.Reset();
		World->SweepMultiByProfile(SampleHits, PreviousPoints[Index], CurrentPointsBuffer[Index], FQuat::Identity,
			TerPlayerAttackComponentPrivate::PlayerAttackProfile, Shape, QueryParams);
		SweepHits.Append(SampleHits);
		if (ActiveHitVFXSettings.ScratchSystem)
		{
			for (int32 HitIndex = 0; HitIndex < SampleHits.Num(); ++HitIndex)
			{
				ScratchHitSampleIndices.Add(Index);
			}
		}
	}
	DrawTraceDebug(Base, Tip, CurrentPointsBuffer);
	const FVector PreviousCenter = (PreviousPoints[0] + PreviousPoints.Last()) * 0.5f;
	ActiveHitVFX.WeaponTraceDirection = (Base + Tip) * 0.5f - PreviousCenter;
	Swap(PreviousPoints, CurrentPointsBuffer);
	const uint32 Revision = TraceRevision;
	OnBladeSampled.Broadcast(Base, Tip);
	if (TraceRevision == Revision) ProcessHits(SweepHits);
	if (TraceRevision == Revision) UpdateScratchContacts();
}

void UTerPlayerAttackComponent::ConfirmScratchHit(AActor* Target)
{
	if (bTracing && ActiveHitVFXSettings.ScratchSystem && AttackShape == ETerPlayerAttackShape::WeaponTrace &&
		IsValid(Target) && HitComponents.Contains(Target))
	{
		ScratchTargets.Add(Target);
	}
}

void UTerPlayerAttackComponent::UpdateScratchContacts()
{
	if (!ActiveHitVFXSettings.ScratchSystem) return;
	for (auto& Pair : ScratchContacts) Pair.Value.bSeen = false;
	for (int32 HitIndex = 0; HitIndex < SweepHits.Num(); ++HitIndex)
	{
		const FHitResult& Hit = SweepHits[HitIndex];
		UPrimitiveComponent* Component = Hit.GetComponent();
		if (!IsValid(Component) || !ScratchTargets.Contains(Hit.GetActor())) continue;
		const int32 SampleIndex = ScratchHitSampleIndices[HitIndex];
		FScratchContact* Contact = ScratchContacts.Find(Component);
		if (Contact && (Contact->SampleIndex != SampleIndex || Contact->bSeen)) continue;
		if (!Contact)
		{
			const FTransform SurfaceTransform = Component->GetSocketTransform(Hit.BoneName);
			const FVector Normal = Hit.ImpactNormal.GetSafeNormal();
			FVector Direction = ActiveHitVFXSettings.ScratchDirection.IsNearlyZero()
				? Hit.TraceEnd - Hit.TraceStart
				: GetOwner()->GetActorTransform().TransformVectorNoScale(ActiveHitVFXSettings.ScratchDirection);
			Direction = Direction.GetSafeNormal();
			if (Normal.IsNearlyZero() || Direction.IsNearlyZero()) continue;
			Contact = &ScratchContacts.Add(Component);
			Contact->HitComponent = Component;
			Contact->BoneName = Hit.BoneName;
			Contact->SampleIndex = SampleIndex;
			const FTransform WorldTransform(FRotationMatrix::MakeFromXZ(Direction, Normal).ToQuat(),
				Hit.ImpactPoint + Normal * 0.5f);
			Contact->SpawnTransform = ActiveHitVFXSettings.bAttachScratchToTarget
				? WorldTransform.GetRelativeTransform(SurfaceTransform)
				: WorldTransform;
			Contact->SpawnTransform.SetScale3D(FVector::OneVector);
			Contact->PreviousLocalPosition = SurfaceTransform.InverseTransformPosition(Hit.Location);
		}
		const FTransform SurfaceTransform = Component->GetSocketTransform(Contact->BoneName);
		const FVector LocalPosition = SurfaceTransform.InverseTransformPosition(Hit.Location);
		const FVector Delta = LocalPosition - Contact->PreviousLocalPosition;
		Contact->Length += SurfaceTransform.TransformVector(Delta).Size();
		Contact->PreviousLocalPosition = LocalPosition;
		Contact->bSeen = true;
	}
	for (auto It = ScratchContacts.CreateIterator(); It; ++It)
	{
		if (!It.Value().bSeen)
		{
			FinishedScratchContacts.Add(MoveTemp(It.Value()));
			It.RemoveCurrent();
		}
	}
}

void UTerPlayerAttackComponent::FlushScratchContacts(bool bFinishAll)
{
	if (bFinishAll)
	{
		for (auto& Pair : ScratchContacts) FinishedScratchContacts.Add(MoveTemp(Pair.Value));
		ScratchContacts.Reset();
	}
	const auto UpdateEffect = [this](FScratchContact& Contact, bool bFinished)
	{
		const bool bAttachToTarget = ActiveHitVFXSettings.bAttachScratchToTarget;
		UPrimitiveComponent* AttachParent = bAttachToTarget ? Contact.HitComponent.Get() : nullptr;
		if (!Contact.bSpawnAttempted && (!bAttachToTarget || AttachParent) && Contact.Length > UE_SMALL_NUMBER)
		{
			Contact.bSpawnAttempted = true;
			Contact.Effect = UTerBulletTimeNiagaraComponent::Spawn(ActiveHitVFXSettings.ScratchSystem, GetOwner(),
				Contact.SpawnTransform, AttachParent, Contact.BoneName, true, false);
			if (UTerBulletTimeNiagaraComponent* Effect = Contact.Effect.Get())
			{
				Effect->SetVariableFloat(TerPlayerAttackComponentPrivate::ScratchLengthParameter, Contact.Length);
				Effect->SetVariableBool(TerPlayerAttackComponentPrivate::ScratchContactParameter, !bFinished);
				Effect->Activate(true);
				Contact.SentLength = Contact.Length;
			}
		}
		if (UTerBulletTimeNiagaraComponent* Effect = Contact.Effect.Get())
		{
			if (Contact.SentLength != Contact.Length)
			{
				Effect->SetVariableFloat(TerPlayerAttackComponentPrivate::ScratchLengthParameter, Contact.Length);
				Contact.SentLength = Contact.Length;
			}
			if (bFinished)
			{
				Effect->SetVariableBool(TerPlayerAttackComponentPrivate::ScratchContactParameter, false);
				// Allow a contact completed in one update to spawn its initial particle before stopping emission.
				GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Effect,
					[Effect]() { Effect->Deactivate(); }));
			}
		}
	};
	for (auto& Pair : ScratchContacts) UpdateEffect(Pair.Value, false);
	for (FScratchContact& Contact : FinishedScratchContacts) UpdateEffect(Contact, true);
	FinishedScratchContacts.Reset();
}

void UTerPlayerAttackComponent::SweepArea()
{
	UWorld* World = GetWorld();
	if (!World || !GetOwner()) return;
	const USceneComponent* Mesh = AreaMesh.Get();
	if (!Mesh)
	{
		EndTrace();
		return;
	}
	const FTransform Transform = LocalAreaTransform * Mesh->GetComponentTransform();
	if (Transform.ContainsNaN()) return;
	const FVector Scale = Transform.GetScale3D().GetAbs();
	const FVector Center = Transform.GetLocation();
	const FQuat Rotation = Transform.GetRotation();
	const FCollisionShape Shape = AttackShape == ETerPlayerAttackShape::Box
		? FCollisionShape::MakeBox(AreaBoxSize * Scale * 0.5f)
		: FCollisionShape::MakeSphere(AreaSphereRadius * Scale.GetMax());
	if (Scale.GetMin() <= UE_SMALL_NUMBER) return;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerPlayerAttackArea), false, GetOwner());
	QueryParams.bFindInitialOverlaps = true;
	if (WeaponMesh.IsValid()) QueryParams.AddIgnoredActor(WeaponMesh->GetOwner());
	SweepHits.Reset();
	if (World->WorldType != EWorldType::EditorPreview)
	{
		World->SweepMultiByProfile(SweepHits, PreviousAreaTransform.GetLocation(), Center, Rotation,
			TerPlayerAttackComponentPrivate::PlayerAttackProfile, Shape, QueryParams);
		for (FHitResult& Hit : SweepHits)
		{
			const TSet<TWeakObjectPtr<UPrimitiveComponent>>* PreviousContacts = HitComponents.Find(Hit.GetActor());
			if (Hit.bStartPenetrating && Hit.GetComponent() &&
				(!PreviousContacts || !PreviousContacts->Contains(Hit.GetComponent())))
			{
				FVector ContactPoint;
				if (Hit.GetComponent()->GetClosestPointOnCollision(Center, ContactPoint, Hit.BoneName) >= 0.0f)
				{
					Hit.ImpactPoint = ContactPoint;
				}
			}
		}
	}
#if ENABLE_DRAW_DEBUG && !UE_BUILD_SHIPPING
	if (DebugSettings.bShowTrace)
	{
		if (Shape.IsBox()) DrawDebugBox(World, Center, Shape.GetBox(), Rotation, FColor::Cyan, false, 0.05f);
		else DrawDebugSphere(World, Center, Shape.GetSphereRadius(), 16, FColor::Cyan, false, 0.05f);
	}
#endif
	PreviousAreaTransform = Transform;
	ProcessHits(SweepHits);
}

void UTerPlayerAttackComponent::ProcessHits(const TArray<FHitResult>& Hits)
{
#if ENABLE_DRAW_DEBUG && !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
#endif
	TArray<TPair<FHitResult, bool>, TInlineAllocator<8>> NewHits;
#if !UE_BUILD_SHIPPING
	TSet<TWeakObjectPtr<AActor>> DebugDuplicateActors;
#endif
	for (const FHitResult& Hit : Hits)
	{
		AActor* Actor = Hit.GetActor();
		if (IsValid(Actor) && !HitComponents.Contains(Actor))
		{
			HitComponents.Add(Actor).Add(Hit.GetComponent());
			// Reuse the blade sweep and its per-attack deduplication for environment impacts.
			// Enemy reactions keep their existing damage receiver route.
			if (AttackShape == ETerPlayerAttackShape::WeaponTrace && !Cast<APawn>(Actor) &&
				Hit.PhysMaterial.IsValid() && ActiveHitVFX.DefaultProfile && ActiveHitVFX.DefaultProfile->SurfaceHitProfile &&
				!ActiveHitVFX.EffectTag.MatchesTagExact(TerCombatGameplayTags::VFX_Hit_None))
			{
				if (const FTerHitVFXSettings* Effect = ActiveHitVFX.DefaultProfile->SurfaceHitProfile->FindEffect(
					Hit.PhysMaterial.Get(), ActiveHitVFX.DefaultProfile->SurfaceHitWeapon))
				{
					const FVector Normal = Hit.ImpactNormal.GetSafeNormal();
					FVector Tangent = FVector::VectorPlaneProject(ActiveHitVFX.WeaponTraceDirection, Normal).GetSafeNormal();
					if (Tangent.IsNearlyZero())
					{
						FVector Other;
						Normal.FindBestAxisVectors(Tangent, Other);
					}
					const FTransform Impact(FRotationMatrix::MakeFromZX(Normal, Tangent).ToQuat(),
						Hit.ImpactPoint + Normal * 1.0f);
					UTerHitVFXComponent::PlayEffect(*Effect, GetOwner(), Hit, Impact);
				}
			}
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
	const uint32 CurrentRevision = TraceRevision;
	const FGameplayTag ReactionStageOverride = ActiveReactionStageOverride;
	const ETerHitStopOverride HitStopOverride = ActiveHitStopOverride;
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
			OnArmorTraceHit.Broadcast(Hit, ReactionStageOverride, HitStopOverride);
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
		OnTraceHit.Broadcast(Hit, ReactionStageOverride, HitStopOverride);
		if (TraceRevision != CurrentRevision)
		{
			break;
		}
	}
}

void UTerPlayerAttackComponent::DrawTraceDebug(const FVector& Base, const FVector& Tip,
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

void UTerPlayerAttackComponent::EndTrace(UAnimNotifyState* Source, const FAnimNotifyEventReference* EventReference)
{
	if (EventReference && !MatchesNotify(Source, *EventReference))
	{
		return;
	}
	if (bTracing && (!Source || ActiveSource.Get() == Source))
	{
		const uint32 Revision = TraceRevision;
		if (EventReference && UAnimNotifyLibrary::NotifyStateReachedEnd(*EventReference))
		{
			if (AttackShape == ETerPlayerAttackShape::WeaponTrace) SampleTraceUntil(BladeSampler.GetEndTime(), true);
			else SweepArea();
		}
		if (TraceRevision != Revision)
		{
			return;
		}
#if !UE_BUILD_SHIPPING
		RecordTraceDebug(FString::Printf(TEXT("Interval ended; totals: %d hits, %d duplicate exclusions"),
			DebugHitCount, DebugDuplicateHitCount));
#endif
		ResetTrace();
	}
}

#if !UE_BUILD_SHIPPING
FString UTerPlayerAttackComponent::GetDebugBladeFailure() const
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

void UTerPlayerAttackComponent::RecordTraceDebug(const FString& Result)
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

void UTerPlayerAttackComponent::ResetTrace()
{
	const bool bWasTracing = bTracing;
	FlushScratchContacts(true);
	ScratchTargets.Reset();
	ScratchHitSampleIndices.Reset();
	if (UTerPoiseComponent* Poise = ActivePoise.Get())
	{
		Poise->RemoveAttackHyperArmor(PoiseHandle);
	}
	ActivePoise.Reset();
	PoiseHandle = FTerHyperArmorHandle();
	DamageMultiplier = 1.0f;
	ActiveReactionStageOverride = FGameplayTag();
	ActiveHitStopOverride = ETerHitStopOverride::UseAttack;
	ActiveHitVFX = FTerHitVFXRequest();
	ActiveHitVFXSettings = FTerHitVFXEntry();
	bTracing = false;
	ActiveSource = nullptr;
	ActiveScarMaterial = nullptr;
	bScarSuppressed = false;
	BladeSampler.Reset();
	NotifyInstanceId = INDEX_NONE;
	MontageInstanceId = INDEX_NONE;
	TraceData = nullptr;
	BaseOffset = FVector::ZeroVector;
	TipOffset = FVector::ZeroVector;
	PreviousPoints.Reset();
	CurrentPointsBuffer.Reset();
	SweepHits.Reset();
	SampleHits.Reset();
	HitComponents.Reset();
	AttackShape = ETerPlayerAttackShape::WeaponTrace;
	AreaMesh.Reset();
	++TraceRevision;
	if (bWasTracing)
	{
		OnTraceEnded.Broadcast();
	}
}

void UTerPlayerAttackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetTrace();
	Super::EndPlay(EndPlayReason);
}
