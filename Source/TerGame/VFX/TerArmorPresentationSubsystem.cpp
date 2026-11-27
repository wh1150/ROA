#include "VFX/TerArmorPresentationSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Physics/TerPhysics.h"
#include "TimerManager.h"
#include "VFX/TerArmorPresentationSettings.h"
#include "VFX/TerArmorVFXComponent.h"
#include "VFX/TerArmorVFXProfile.h"

FVector UTerArmorPresentationSubsystem::ViewLocation() const
{
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	return Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;
}

bool UTerArmorPresentationSubsystem::IsInDetailRange(const FVector& Position) const
{
	return GetWorld() && GetWorld()->GetNetMode() != NM_DedicatedServer
		&& FVector::DistSquared(Position, ViewLocation())
			<= FMath::Square(GetDefault<UTerArmorPresentationSettings>()->DetailDistance);
}

UNiagaraComponent* UTerArmorPresentationSubsystem::SpawnBurst(UNiagaraSystem* System, const FTransform& Transform,
	const ETerArmorBurstPriority Priority)
{
	const UTerArmorPresentationSettings* Settings = GetDefault<UTerArmorPresentationSettings>();
	if (bShuttingDown || !System || Settings->MaxBurstSystems <= 0 || !IsInDetailRange(Transform.GetLocation()))
	{
		return nullptr;
	}

	ReleaseExpiredBursts();
	if (Bursts.Num() >= Settings->MaxBurstSystems)
	{
		// Replace the lowest priority, farthest burst. Never replace a higher priority or a nearer equal one.
		const FVector View = ViewLocation();
		const double NewDistance = FVector::DistSquared(Transform.GetLocation(), View);
		int32 VictimIndex = INDEX_NONE;
		double VictimDistance = 0.0;
		for (int32 Index = 0; Index < Bursts.Num(); ++Index)
		{
			const FBurstSlot& Slot = Bursts[Index];
			const double Distance = FVector::DistSquared(Slot.Location, View);
			if (Slot.Priority > Priority || (Slot.Priority == Priority && Distance <= NewDistance))
			{
				continue;
			}
			if (VictimIndex == INDEX_NONE || Slot.Priority < Bursts[VictimIndex].Priority
				|| (Slot.Priority == Bursts[VictimIndex].Priority && Distance > VictimDistance))
			{
				VictimIndex = Index;
				VictimDistance = Distance;
			}
		}
		if (VictimIndex == INDEX_NONE)
		{
			return nullptr;
		}
		if (UNiagaraComponent* Victim = Bursts[VictimIndex].Component.Get())
		{
			ReleaseBurst(Victim, true);
		}
		else
		{
			Bursts.RemoveAt(VictimIndex);
		}
	}

	UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System,
		Transform.GetLocation(), Transform.Rotator(), Transform.GetScale3D(), false, false,
		ENCPoolMethod::ManualRelease, true);
	if (Component)
	{
		FBurstSlot& Slot = Bursts.AddDefaulted_GetRef();
		Slot.Component = Component;
		Slot.Expires = GetWorld()->GetTimeSeconds() + FMath::Max(0.1f, Settings->MaxBurstLifetime);
		Slot.Location = Transform.GetLocation();
		Slot.Priority = Priority;
		Component->OnSystemFinished.AddUniqueDynamic(this, &ThisClass::HandleBurstFinished);
		ScheduleBurstExpiry();
	}
	return Component;
}

void UTerArmorPresentationSubsystem::HandleBurstFinished(UNiagaraComponent* Component)
{
	if (ReleaseBurst(Component, false) && !bShuttingDown)
	{
		ScheduleBurstExpiry();
	}
}

bool UTerArmorPresentationSubsystem::ReleaseBurst(UNiagaraComponent* Component, const bool bImmediate)
{
	if (!Component || !Bursts.RemoveAll([Component](const FBurstSlot& Slot) { return Slot.Component == Component; }))
	{
		return false;
	}
	// Unbind first so an immediate deactivation does not re-enter HandleBurstFinished.
	Component->OnSystemFinished.RemoveDynamic(this, &ThisClass::HandleBurstFinished);
	if (bImmediate)
	{
		Component->DeactivateImmediate();
	}
	Component->ReleaseToPool();
	return true;
}

void UTerArmorPresentationSubsystem::ScheduleBurstExpiry()
{
	GetWorld()->GetTimerManager().ClearTimer(BurstTimer);
	Bursts.RemoveAll([](const FBurstSlot& Slot) { return !Slot.Component.IsValid(); });
	if (Bursts.IsEmpty() || bShuttingDown)
	{
		return;
	}
	double Next = Bursts[0].Expires;
	for (const FBurstSlot& Slot : Bursts)
	{
		Next = FMath::Min(Next, Slot.Expires);
	}
	GetWorld()->GetTimerManager().SetTimer(BurstTimer, this, &ThisClass::ReleaseExpiredBursts,
		FMath::Max(0.01, Next - GetWorld()->GetTimeSeconds()), false);
}

void UTerArmorPresentationSubsystem::ReleaseExpiredBursts()
{
	const double Now = GetWorld()->GetTimeSeconds();
	TArray<TWeakObjectPtr<UNiagaraComponent>, TInlineAllocator<32>> Expired;
	for (const FBurstSlot& Slot : Bursts)
	{
		if (Slot.Expires <= Now || (Slot.Component.IsValid() && Slot.Component->IsComplete()))
		{
			Expired.Add(Slot.Component);
		}
	}
	for (const TWeakObjectPtr<UNiagaraComponent>& Weak : Expired)
	{
		ReleaseBurst(Weak.Get(), true);
	}
	ScheduleBurstExpiry();
}

void UTerArmorPresentationSubsystem::SpawnDebris(TConstArrayView<FTerArmorDebrisPiece> Pieces,
	USkeletalMeshComponent* Source, const FVector& Origin, const FVector& OwnerVelocity, const bool bKeepUntilLevelUnload)
{
	if (bShuttingDown || !Source || GetWorld()->GetNetMode() == NM_DedicatedServer
		|| (!bKeepUntilLevelUnload && !IsInDetailRange(Origin)))
	{
		return;
	}
	const UTerArmorPresentationSettings* Settings = GetDefault<UTerArmorPresentationSettings>();
	if (!bKeepUntilLevelUnload && Settings->MaxDebrisBodies <= 0)
	{
		return;
	}

	// Stored in the source's space so a queued piece still bursts from where the armor is when it activates.
	const FVector LocalOrigin = Source->GetComponentTransform().InverseTransformPosition(Origin);
	int32 Queued = 0;
	for (const FTerArmorDebrisPiece& Piece : Pieces)
	{
		if (!bKeepUntilLevelUnload
			&& (Queued >= Settings->MaxPiecesPerBreak || PendingDebris.Num() >= Settings->MaxDebrisBodies))
		{
			break;
		}
		if (!Piece.Mesh || !Source->DoesSocketExist(Piece.Bone))
		{
			continue;
		}
		FPendingDebris& Request = PendingDebris.AddDefaulted_GetRef();
		Request.Source = Source;
		Request.Mesh = Piece.Mesh;
		Request.Bone = Piece.Bone;
		Request.BoneLocalTransform = Piece.BoneLocalTransform;
		Request.Origin = LocalOrigin;
		Request.OwnerVelocity = OwnerVelocity;
		Request.LaunchDirection = Piece.LaunchDirection;
		Request.bKeepUntilLevelUnload = bKeepUntilLevelUnload;
		++Queued;
	}
	if (!PendingDebris.IsEmpty() && !QueueTimer.IsValid())
	{
		QueueTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::ProcessDebrisQueue);
	}
}

void UTerArmorPresentationSubsystem::ProcessDebrisQueue()
{
	QueueTimer.Invalidate();
	if (bShuttingDown)
	{
		return;
	}
	ReleaseExpiredDebris();
	const UTerArmorPresentationSettings* Settings = GetDefault<UTerArmorPresentationSettings>();
	const double Now = GetWorld()->GetTimeSeconds();
	const int32 Count = FMath::Min(PendingDebris.Num(), FMath::Max(1, Settings->MaxDebrisActivationsPerFrame));
	for (int32 QueueIndex = 0; QueueIndex < Count; ++QueueIndex)
	{
		const FPendingDebris& Request = PendingDebris[QueueIndex];
		USkeletalMeshComponent* Source = Request.Source.Get();
		if (!Source || !Request.Mesh.IsValid() || !Source->GetOwner() || !Source->DoesSocketExist(Request.Bone)
			|| (!Request.bKeepUntilLevelUnload && Settings->MaxDebrisBodies <= 0))
		{
			continue;
		}

		int32 SlotIndex = INDEX_NONE;
		if (!Request.bKeepUntilLevelUnload)
		{
			SlotIndex = Debris.IndexOfByPredicate([Now](const FDebrisSlot& Slot)
			{
				return !Slot.Actor.IsValid() || Slot.Expires <= Now;
			});
			if (SlotIndex == INDEX_NONE)
			{
				if (Debris.Num() < Settings->MaxDebrisBodies)
				{
					SlotIndex = Debris.AddDefaulted();
				}
				else
				{
					SlotIndex = 0;
					for (int32 Index = 1; Index < Debris.Num(); ++Index)
					{
						if (Debris[Index].Expires < Debris[SlotIndex].Expires)
						{
							SlotIndex = Index;
						}
					}
				}
			}
		}

		// Persistent remains are level-owned actors, never slots that can expire or be recycled.
		FDebrisSlot* Slot = SlotIndex != INDEX_NONE ? &Debris[SlotIndex] : nullptr;
		AStaticMeshActor* Actor = Slot ? Slot->Actor.Get() : nullptr;
		if (!Actor)
		{
			FActorSpawnParameters Params;
			if (Request.bKeepUntilLevelUnload)
			{
				Params.OverrideLevel = Source->GetOwner()->GetLevel();
				// The broken actor owns its remains so it can clear them (e.g. a respawn reset replacing the MULE).
				Params.Owner = Source->GetOwner();
			}
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Actor = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform::Identity, Params);
			if (!Actor)
			{
				continue;
			}
			Actor->SetActorTickEnabled(false);
			Actor->SetMobility(EComponentMobility::Movable);
			if (Slot)
			{
				Slot->Actor = Actor;
			}
		}

		const FTransform Transform = Request.BoneLocalTransform * Source->GetSocketTransform(Request.Bone);
		const FVector Origin = Source->GetComponentTransform().TransformPosition(Request.Origin);
		FVector Outward = Request.LaunchDirection.IsNearlyZero()
			? (Transform.GetLocation() - Origin).GetSafeNormal2D()
			: Source->GetSocketTransform(Request.Bone).TransformVectorNoScale(Request.LaunchDirection).GetSafeNormal2D();
		if (Outward.IsNearlyZero())
		{
			Outward = Source->GetForwardVector().GetSafeNormal2D();
		}
		const FVector Direction = (Outward + FMath::VRand() * Settings->DebrisDirectionJitter).GetSafeNormal2D();
		const FVector Velocity = Request.OwnerVelocity
			+ Direction * FMath::FRandRange(Settings->DebrisHorizontalSpeedMin, Settings->DebrisHorizontalSpeedMax)
			+ FVector(0.0, 0.0, FMath::FRandRange(Settings->DebrisVerticalSpeedMin, Settings->DebrisVerticalSpeedMax));

		UStaticMeshComponent* Mesh = Actor->GetStaticMeshComponent();
		Mesh->SetSimulatePhysics(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetStaticMesh(Request.Mesh.Get());
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCollisionObjectType(ECC_PhysicsBody);
		Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Mesh->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Mesh->SetCollisionResponseToChannel(TerObjectType::Obstacle, ECR_Block);
		Actor->SetActorTransform(Transform);
		Actor->SetActorHiddenInGame(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Mesh->SetSimulatePhysics(true);
		Mesh->SetPhysicsLinearVelocity(Velocity);
		Mesh->SetPhysicsAngularVelocityInDegrees(
			FMath::VRand() * FMath::FRandRange(Settings->DebrisSpinMin, Settings->DebrisSpinMax));
		if (Slot)
		{
			Slot->Expires = Now + FMath::Max(0.1f, Settings->DebrisLifetime);
		}
	}
	PendingDebris.RemoveAt(0, Count, EAllowShrinking::No);
	ScheduleDebrisExpiry();
	if (!PendingDebris.IsEmpty())
	{
		QueueTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::ProcessDebrisQueue);
	}
}

void UTerArmorPresentationSubsystem::ScheduleDebrisExpiry()
{
	const double Now = GetWorld()->GetTimeSeconds();
	double Next = TNumericLimits<double>::Max();
	for (const FDebrisSlot& Slot : Debris)
	{
		if (Slot.Actor.IsValid() && Slot.Expires > Now)
		{
			Next = FMath::Min(Next, Slot.Expires);
		}
	}
	GetWorld()->GetTimerManager().ClearTimer(DebrisTimer);
	if (Next != TNumericLimits<double>::Max())
	{
		GetWorld()->GetTimerManager().SetTimer(DebrisTimer, this, &ThisClass::ReleaseExpiredDebris,
			FMath::Max(0.01, Next - Now), false);
	}
}

void UTerArmorPresentationSubsystem::ReleaseExpiredDebris()
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (FDebrisSlot& Slot : Debris)
	{
		if (Slot.Expires <= 0 || Slot.Expires > Now || !Slot.Actor.IsValid())
		{
			continue;
		}
		UStaticMeshComponent* Mesh = Slot.Actor->GetStaticMeshComponent();
		Mesh->SetSimulatePhysics(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Slot.Actor->SetActorHiddenInGame(true);
		Mesh->SetStaticMesh(nullptr);
		Slot.Expires = 0;
	}
	ScheduleDebrisExpiry();
}

void UTerArmorPresentationSubsystem::UpdateDamageSource(UTerArmorVFXComponent* Source, bool bWanted)
{
	if (bShuttingDown || !Source || !GetWorld() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	if (bWanted)
	{
		DamageSources.AddUnique(Source);
	}
	else
	{
		DamageSources.Remove(Source);
		Source->SetDamageBudgetGranted(false);
	}
	RefreshDamageBudget();
	if (!DamageSources.IsEmpty() && !GetWorld()->GetTimerManager().IsTimerActive(VisibilityTimer))
	{
		GetWorld()->GetTimerManager().SetTimer(VisibilityTimer, this, &ThisClass::RefreshDamageBudget,
			FMath::Max(0.1f, GetDefault<UTerArmorPresentationSettings>()->VisibilityRefreshInterval), true);
	}
}

void UTerArmorPresentationSubsystem::RefreshDamageBudget()
{
	if (bShuttingDown || !GetWorld() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	DamageSources.RemoveAll([](const TWeakObjectPtr<UTerArmorVFXComponent>& Weak)
	{
		return !Weak.IsValid() || !Weak->GetOwner();
	});
	if (DamageSources.IsEmpty())
	{
		GetWorld()->GetTimerManager().ClearTimer(VisibilityTimer);
		return;
	}

	// Characters already showing damage keep a distance bias so the budget edge does not toggle every refresh.
	const UTerArmorPresentationSettings* Settings = GetDefault<UTerArmorPresentationSettings>();
	const FVector View = ViewLocation();
	const double KeepScale = FMath::Square(1.0 - FMath::Clamp(Settings->DamageBudgetHysteresis, 0.0f, 0.9f));
	const double DetailDistanceSquared = FMath::Square(Settings->DetailDistance);
	const bool bCanShow = GetWorld()->GetNetMode() != NM_DedicatedServer;
	struct FCandidate
	{
		UTerArmorVFXComponent* Source;
		double Score;
	};
	TArray<FCandidate, TInlineAllocator<32>> Candidates;
	for (const TWeakObjectPtr<UTerArmorVFXComponent>& Weak : DamageSources)
	{
		UTerArmorVFXComponent* Source = Weak.Get();
		const double DistanceSquared = FVector::DistSquared(Source->GetOwner()->GetActorLocation(), View);
		Candidates.Add({ Source, DistanceSquared * (Source->IsDamageBudgetGranted() ? KeepScale : 1.0) });
	}
	Candidates.Sort([](const FCandidate& Left, const FCandidate& Right) { return Left.Score < Right.Score; });
	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
	{
		Candidates[Index].Source->SetDamageBudgetGranted(bCanShow && Index < Settings->MaxDamagedCharacters
			&& Candidates[Index].Score <= DetailDistanceSquared);
	}
}

void UTerArmorPresentationSubsystem::RegisterCorpse(UTerArmorVFXComponent* Source)
{
	if (bShuttingDown || !Source || !Source->GetOwner())
	{
		return;
	}
	Corpses.RemoveAll([](const TWeakObjectPtr<UTerArmorVFXComponent>& Weak)
	{
		return !Weak.IsValid() || !Weak->GetOwner() || !Weak->IsCorpseHolding();
	});
	Corpses.AddUnique(Source);

	const int32 Limit = FMath::Max(1, GetDefault<UTerArmorPresentationSettings>()->MaxCorpses);
	const FVector View = ViewLocation();
	while (Corpses.Num() > Limit)
	{
		int32 Farthest = 0;
		for (int32 Index = 1; Index < Corpses.Num(); ++Index)
		{
			if (FVector::DistSquared(Corpses[Index]->GetOwner()->GetActorLocation(), View)
				> FVector::DistSquared(Corpses[Farthest]->GetOwner()->GetActorLocation(), View))
			{
				Farthest = Index;
			}
		}
		UTerArmorVFXComponent* Expired = Corpses[Farthest].Get();
		Corpses.RemoveAt(Farthest);
		// Dissolving keeps the removal readable; the soft overrun lasts at most one dissolve duration.
		Expired->ExpireCorpse();
	}
}

void UTerArmorPresentationSubsystem::Unregister(UTerArmorVFXComponent* Source)
{
	DamageSources.Remove(Source);
	Corpses.Remove(Source);
	RefreshDamageBudget();
}

void UTerArmorPresentationSubsystem::Deinitialize()
{
	bShuttingDown = true;
	GetWorld()->GetTimerManager().ClearTimer(VisibilityTimer);
	GetWorld()->GetTimerManager().ClearTimer(DebrisTimer);
	GetWorld()->GetTimerManager().ClearTimer(QueueTimer);
	GetWorld()->GetTimerManager().ClearTimer(BurstTimer);
	while (!Bursts.IsEmpty())
	{
		if (UNiagaraComponent* Component = Bursts.Last().Component.Get())
		{
			ReleaseBurst(Component, true);
		}
		else
		{
			Bursts.Pop();
		}
	}
	for (const FDebrisSlot& Slot : Debris)
	{
		if (Slot.Actor.IsValid())
		{
			Slot.Actor->Destroy();
		}
	}
	Debris.Reset();
	PendingDebris.Reset();
	DamageSources.Reset();
	Corpses.Reset();
	Super::Deinitialize();
}
