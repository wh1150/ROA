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
		&& FVector::DistSquared(Position, ViewLocation()) <= FMath::Square(GetDefault<UTerArmorPresentationSettings>()->DetailDistance);
}

UNiagaraComponent* UTerArmorPresentationSubsystem::SpawnBurst(UNiagaraSystem* System, const FTransform& Transform)
{
	if (bShuttingDown || !System || !IsInDetailRange(Transform.GetLocation())) return nullptr;
	ReleaseExpiredBursts();
	if (Bursts.Num() >= GetDefault<UTerArmorPresentationSettings>()->MaxBurstSystems) return nullptr;
	UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System,
		Transform.GetLocation(), Transform.Rotator(), Transform.GetScale3D(), false, false, ENCPoolMethod::ManualRelease, true);
	if (Component)
	{
		FBurstSlot Slot; Slot.Component=Component;
		Slot.Expires=GetWorld()->GetTimeSeconds()+FMath::Max(0.1f,GetDefault<UTerArmorPresentationSettings>()->MaxBurstLifetime);
		Bursts.Add(Slot);
		Component->OnSystemFinished.AddUniqueDynamic(this,&ThisClass::HandleBurstFinished);
		ScheduleBurstExpiry();
	}
	return Component;
}

void UTerArmorPresentationSubsystem::HandleBurstFinished(UNiagaraComponent* Component)
{
	if (!Component || !Bursts.RemoveAll([Component](const FBurstSlot& Slot) { return Slot.Component==Component; })) return;
	Component->OnSystemFinished.RemoveDynamic(this,&ThisClass::HandleBurstFinished);
	Component->ReleaseToPool();
	if (!bShuttingDown) ScheduleBurstExpiry();
}

void UTerArmorPresentationSubsystem::ScheduleBurstExpiry()
{
	GetWorld()->GetTimerManager().ClearTimer(BurstTimer);
	Bursts.RemoveAll([](const FBurstSlot& Slot) { return !Slot.Component.IsValid(); });
	if (Bursts.IsEmpty() || bShuttingDown) return;
	double Next=Bursts[0].Expires;
	for (const auto& Slot : Bursts) Next=FMath::Min(Next,Slot.Expires);
	GetWorld()->GetTimerManager().SetTimer(BurstTimer,this,&ThisClass::ReleaseExpiredBursts,
		FMath::Max(0.01,Next-GetWorld()->GetTimeSeconds()),false);
}

void UTerArmorPresentationSubsystem::ReleaseExpiredBursts()
{
	const double Now=GetWorld()->GetTimeSeconds();
	TArray<TWeakObjectPtr<UNiagaraComponent>,TInlineAllocator<32>> Expired;
	for (const auto& Slot : Bursts)
		if (Slot.Expires<=Now || (Slot.Component.IsValid() && Slot.Component->IsComplete())) Expired.Add(Slot.Component);
	for (const auto& Weak : Expired)
		if (UNiagaraComponent* Component=Weak.Get())
		{
			Component->DeactivateImmediate();
			HandleBurstFinished(Component);
		}
	ScheduleBurstExpiry();
}

void UTerArmorPresentationSubsystem::SpawnDebris(TConstArrayView<FTerArmorDebrisPiece> Pieces,
	USkeletalMeshComponent* Source, const FVector& Origin, const FVector& OwnerVelocity)
{
	if (bShuttingDown || !Source || !IsInDetailRange(Origin)) return;
	const UTerArmorPresentationSettings* Settings = GetDefault<UTerArmorPresentationSettings>();
	if (Settings->MaxDebrisBodies <= 0) return;
	int32 Spawned = 0;
	for (const FTerArmorDebrisPiece& Piece : Pieces)
	{
		if (Spawned >= Settings->MaxPiecesPerBreak || PendingDebris.Num() >= Settings->MaxDebrisBodies) break;
		if (!Piece.Mesh || !Source->DoesSocketExist(Piece.Bone)) continue;
		FPendingDebris& Request=PendingDebris.AddDefaulted_GetRef();
		Request.Source=Source; Request.Mesh=Piece.Mesh;
		Request.Transform=Piece.BoneLocalTransform * Source->GetSocketTransform(Piece.Bone);
		FVector Outward=(Request.Transform.GetLocation()-Origin).GetSafeNormal2D();
		if (Outward.IsNearlyZero()) Outward=Source->GetForwardVector().GetSafeNormal2D();
		Request.Velocity=OwnerVelocity+(Outward+FMath::VRand()*0.5f).GetSafeNormal2D()*FMath::FRandRange(400.0f,950.0f*2.0f/3.0f)
			+ FVector(0,0,FMath::FRandRange(250.0f*2.0f/3.0f,300.0f));
		++Spawned;
	}
	if (!PendingDebris.IsEmpty() && !QueueTimer.IsValid())
		QueueTimer=GetWorld()->GetTimerManager().SetTimerForNextTick(this,&ThisClass::ProcessDebrisQueue);
}

void UTerArmorPresentationSubsystem::ProcessDebrisQueue()
{
	QueueTimer.Invalidate();
	if (bShuttingDown) return;
	ReleaseExpiredDebris();
	const auto* Settings=GetDefault<UTerArmorPresentationSettings>();
	const double Now=GetWorld()->GetTimeSeconds();
	const int32 Count=FMath::Min(PendingDebris.Num(),FMath::Max(1,Settings->MaxDebrisActivationsPerFrame));
	for (int32 QueueIndex=0; QueueIndex<Count; ++QueueIndex)
	{
		const FPendingDebris& Request=PendingDebris[QueueIndex];
		if (!Request.Source.IsValid() || !Request.Mesh.IsValid() || Settings->MaxDebrisBodies<=0) continue;
		int32 SlotIndex = Debris.IndexOfByPredicate([Now](const FDebrisSlot& Slot) { return !Slot.Actor.IsValid() || Slot.Expires <= Now; });
		if (SlotIndex == INDEX_NONE)
		{
			if (Debris.Num() < Settings->MaxDebrisBodies) SlotIndex = Debris.AddDefaulted();
			else
			{
				SlotIndex = 0;
				for (int32 Index = 1; Index < Debris.Num(); ++Index)
					if (Debris[Index].Expires < Debris[SlotIndex].Expires) SlotIndex = Index;
			}
		}
		FDebrisSlot& Slot = Debris[SlotIndex];
		AStaticMeshActor* Actor = Slot.Actor.Get();
		if (!Actor)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Actor = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform::Identity, Params);
			if (!Actor) continue;
			Actor->SetActorTickEnabled(false);
			Actor->SetMobility(EComponentMobility::Movable);
			Slot.Actor = Actor;
		}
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
		Actor->SetActorTransform(Request.Transform);
		Actor->SetActorHiddenInGame(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Mesh->SetSimulatePhysics(true);
		Mesh->SetPhysicsLinearVelocity(Request.Velocity);
		Mesh->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * FMath::FRandRange(360.0f, 720.0f));
		Slot.Expires = Now + FMath::Max(0.1f, Settings->DebrisLifetime);
	}
	PendingDebris.RemoveAt(0,Count,EAllowShrinking::No);
	ScheduleDebrisExpiry();
	if (!PendingDebris.IsEmpty()) QueueTimer=GetWorld()->GetTimerManager().SetTimerForNextTick(this,&ThisClass::ProcessDebrisQueue);
}

void UTerArmorPresentationSubsystem::ScheduleDebrisExpiry()
{
	const double Now = GetWorld()->GetTimeSeconds();
	double Next = TNumericLimits<double>::Max();
	for (const FDebrisSlot& Slot : Debris)
		if (Slot.Actor.IsValid() && Slot.Expires > Now) Next = FMath::Min(Next, Slot.Expires);
	GetWorld()->GetTimerManager().ClearTimer(DebrisTimer);
	if (Next != TNumericLimits<double>::Max())
		GetWorld()->GetTimerManager().SetTimer(DebrisTimer, this, &ThisClass::ReleaseExpiredDebris, FMath::Max(0.01, Next - Now), false);
}

void UTerArmorPresentationSubsystem::ReleaseExpiredDebris()
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (FDebrisSlot& Slot : Debris)
	{
		if (Slot.Expires <= 0 || Slot.Expires > Now || !Slot.Actor.IsValid()) continue;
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
	if (bShuttingDown || !Source || !GetWorld() || GetWorld()->bIsTearingDown) return;
	if (bWanted) DamageSources.AddUnique(Source);
	else
	{
		DamageSources.Remove(Source);
		Source->SetDamageBudgetGranted(false);
	}
	RefreshDamageBudget();
	if (!DamageSources.IsEmpty() && !GetWorld()->GetTimerManager().IsTimerActive(VisibilityTimer))
		GetWorld()->GetTimerManager().SetTimer(VisibilityTimer, this, &ThisClass::RefreshDamageBudget,
			FMath::Max(0.1f, GetDefault<UTerArmorPresentationSettings>()->VisibilityRefreshInterval), true);
}

void UTerArmorPresentationSubsystem::RefreshDamageBudget()
{
	if (bShuttingDown || !GetWorld() || GetWorld()->bIsTearingDown) return;
	DamageSources.RemoveAll([](const auto& Weak) { return !Weak.IsValid() || !Weak->GetOwner(); });
	const FVector View = ViewLocation();
	DamageSources.Sort([View](const auto& A, const auto& B)
	{
		return FVector::DistSquared(A->GetOwner()->GetActorLocation(), View) < FVector::DistSquared(B->GetOwner()->GetActorLocation(), View);
	});
	const auto* Settings = GetDefault<UTerArmorPresentationSettings>();
	for (int32 Index = 0; Index < DamageSources.Num(); ++Index)
		DamageSources[Index]->SetDamageBudgetGranted(Index < Settings->MaxDamagedCharacters
			&& IsInDetailRange(DamageSources[Index]->GetOwner()->GetActorLocation()));
	if (DamageSources.IsEmpty()) GetWorld()->GetTimerManager().ClearTimer(VisibilityTimer);
}

bool UTerArmorPresentationSubsystem::RegisterCorpse(UTerArmorVFXComponent* Source)
{
	if (bShuttingDown || !Source || !Source->GetOwner()) return false;
	Corpses.RemoveAll([](const auto& Weak) { return !Weak.IsValid() || !Weak->GetOwner(); });
	const int32 Limit = FMath::Max(1, GetDefault<UTerArmorPresentationSettings>()->MaxCorpses);
	Corpses.AddUnique(Source);
	while (Corpses.Num() > Limit)
	{
		const FVector View=ViewLocation();
		int32 Farthest=0;
		for (int32 Index=1; Index<Corpses.Num(); ++Index)
			if (FVector::DistSquared(Corpses[Index]->GetOwner()->GetActorLocation(),View)>
				FVector::DistSquared(Corpses[Farthest]->GetOwner()->GetActorLocation(),View)) Farthest=Index;
		const auto Culled=Corpses[Farthest]; Corpses.RemoveAt(Farthest);
		if (Culled.Get()==Source) return false;
		if (Culled.IsValid() && Culled->GetOwner()) Culled->GetOwner()->Destroy();
	}
	return true;
}

void UTerArmorPresentationSubsystem::Unregister(UTerArmorVFXComponent* Source)
{
	DamageSources.Remove(Source);
	Corpses.Remove(Source);
	RefreshDamageBudget();
}

void UTerArmorPresentationSubsystem::Deinitialize()
{
	bShuttingDown=true;
	GetWorld()->GetTimerManager().ClearTimer(VisibilityTimer);
	GetWorld()->GetTimerManager().ClearTimer(DebrisTimer);
	GetWorld()->GetTimerManager().ClearTimer(QueueTimer);
	GetWorld()->GetTimerManager().ClearTimer(BurstTimer);
	while (!Bursts.IsEmpty())
	{
		const auto Weak=Bursts.Last().Component;
		if (UNiagaraComponent* Component=Weak.Get()) { Component->DeactivateImmediate(); HandleBurstFinished(Component); }
		else Bursts.Pop();
	}
	for (const FDebrisSlot& Slot : Debris) if (Slot.Actor.IsValid()) Slot.Actor->Destroy();
	Debris.Reset(); PendingDebris.Reset(); Bursts.Reset(); DamageSources.Reset(); Corpses.Reset();
	Super::Deinitialize();
}
