#include "TransformMotion/TerWeaponScarComponent.h"

#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifyLibrary.h"
#include "CollisionQueryParams.h"
#include "Components/DecalComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Player/Combat/AttackTrace/TerAttackTraceComponent.h"
#include "Physics/TerPhysics.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectIterator.h"
#include "TransformMotion/TerAnimNotifyState_WeaponScar.h"

namespace TerWeaponScarPrivate
{
	struct FReceiverMask
	{
		int32 Stencil = 0;
		int32 References = 0;
		int32 PreviousStencil = 0;
		ERendererStencilMask PreviousWriteMask = ERendererStencilMask::ERSM_Default;
		bool bPreviousCustomDepth = false;
	};

	// Shared across weapons so one weapon cannot restore a receiver still used by another scar.
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FReceiverMask> ReceiverMasks;
	const FName UseReceiverMask(TEXT("UseReceiverMask"));
	const FName ReceiverStencil(TEXT("ReceiverStencil"));
	const FName Period(TEXT("Period"));
	const FName Age(TEXT("Age"));
	const FName ScarFade(TEXT("ScarFade"));
	const FName Bend(TEXT("Bend"));
	const FName Width(TEXT("Width"));
	const FName UseWorldTime(TEXT("ScarUseWorldTime"));
	const FName StartTime(TEXT("ScarStartTime"));
	const FName EndTime(TEXT("ScarEndTime"));
	const FName FadeDuration(TEXT("ScarFadeDuration"));

	int32 AcquireReceiverMask(UPrimitiveComponent* Surface)
	{
		if (FReceiverMask* Existing = ReceiverMasks.Find(Surface))
		{
			++Existing->References;
			return Existing->Stencil;
		}
		for (auto It = ReceiverMasks.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid()) It.RemoveCurrent();
		}
		// Only inspect occupied IDs when a new receiver is acquired, never per sample or frame.
		bool Used[256] = {};
		for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
		{
			if (It->GetWorld() == Surface->GetWorld() && It->bRenderCustomDepth)
			{
				Used[FMath::Clamp(It->CustomDepthStencilValue, 0, 255)] = true;
			}
		}
		for (const auto& Pair : ReceiverMasks)
		{
			if (Pair.Key.IsValid() && Pair.Key->GetWorld() == Surface->GetWorld())
			{
				Used[Pair.Value.Stencil] = true;
			}
		}
		// 0 is unmarked; 255 is used by the scan effect. Inventory allocates from the low end.
		for (int32 Stencil = 254; Stencil > 0; --Stencil)
		{
			if (Used[Stencil]) continue;
			FReceiverMask& State = ReceiverMasks.Add(Surface);
			State.Stencil = Stencil;
			State.References = 1;
			State.PreviousStencil = Surface->CustomDepthStencilValue;
			State.PreviousWriteMask = Surface->CustomDepthStencilWriteMask;
			State.bPreviousCustomDepth = Surface->bRenderCustomDepth;
			Surface->SetCustomDepthStencilWriteMask(ERendererStencilMask::ERSM_Default);
			Surface->SetCustomDepthStencilValue(Stencil);
			Surface->SetRenderCustomDepth(true);
			return Stencil;
		}
		return 0; // The material hides a masked scar if no receiver ID is available.
	}

	void ReleaseReceiverMask(FTerWeaponScarStrip& Strip)
	{
		if (!Strip.ReceiverStencil) return;
		if (FReceiverMask* State = ReceiverMasks.Find(Strip.Surface))
		{
			if (--State->References == 0)
			{
				if (UPrimitiveComponent* Surface = Strip.Surface.Get(); Surface &&
					Surface->CustomDepthStencilValue == State->Stencil &&
					Surface->CustomDepthStencilWriteMask == ERendererStencilMask::ERSM_Default)
				{
					Surface->SetRenderCustomDepth(State->bPreviousCustomDepth);
					Surface->SetCustomDepthStencilValue(State->PreviousStencil);
					Surface->SetCustomDepthStencilWriteMask(State->PreviousWriteMask);
				}
				ReceiverMasks.Remove(Strip.Surface);
			}
		}
		Strip.ReceiverStencil = 0;
	}
}

UTerWeaponScarComponent::UTerWeaponScarComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Decal(
		TEXT("/Game/Ter/Player/Combat/WeaponScar/MI_WeaponScarDecal_A.MI_WeaponScarDecal_A"));
	DecalMaterial = Decal.Object;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> SparkEffect(
		TEXT("/Game/Ter/Player/Combat/WeaponScar/NS_WeaponScarSparks.NS_WeaponScarSparks"));
	SparkSystem = SparkEffect.Object;
}

int32 UTerWeaponScarComponent::BeginScar(UMaterialInterface* Material)
{
	UMaterialInterface* SelectedMaterial = Material ? Material : DecalMaterial.Get();
	if (!bEnabled || !IsValid(SelectedMaterial) || Strips.IsEmpty() || GetNetMode() == NM_DedicatedServer || LastScarHandle == MAX_int32)
	{
		return INDEX_NONE;
	}
	EndScar(ActiveScarHandle);
	ActiveScarMaterial = SelectedMaterial;
	ActiveLifetime = FMath::Max(Lifetime, 0.1f);
	float MaterialPeriod = 0.0f;
	if (SelectedMaterial->GetScalarParameterValue(FMaterialParameterInfo(TerWeaponScarPrivate::Period), MaterialPeriod))
	{
		// Keep the pool slot alive long enough for a longer-lived MI, without changing its animation.
		ActiveLifetime = FMath::Max(ActiveLifetime, MaterialPeriod);
	}
	ActiveFadeDuration = FMath::Clamp(FadeDuration, 0.01f, ActiveLifetime);
	bHasBladeSample = false;
	ActiveScarHandle = ++LastScarHandle;
	SetComponentTickEnabled(true);
	return ActiveScarHandle;
}

void UTerWeaponScarComponent::UpdateScar(int32 Handle, const FVector& RayStart, const FVector& RayEnd)
{
	UpdateScarSample(Handle, RayStart, RayEnd, false);
}

void UTerWeaponScarComponent::UpdateScarSample(int32 Handle, const FVector& RayStart, const FVector& RayEnd,
	const bool bDensePoseSample)
{
	if (Handle == INDEX_NONE || Handle != ActiveScarHandle || !bEnabled)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (bHasBladeSample && Now <= PreviousSampleTime && RayStart.Equals(PreviousRayStart) && RayEnd.Equals(PreviousTip))
	{
		return;
	}
	ProcessBladeFrame(RayStart, RayEnd, Now, !bHasBladeSample, bDensePoseSample);
	bHasBladeSample = true;
	SetComponentTickEnabled(true);
}

void UTerWeaponScarComponent::EndScar(int32 Handle)
{
	if (Handle == INDEX_NONE || Handle != ActiveScarHandle)
	{
		return;
	}
	ActiveScarHandle = INDEX_NONE;
	ActiveScarMaterial = nullptr;
	bHasBladeSample = false;
	FinishContact();
}

bool UTerWeaponScarComponent::MatchesScarNotify(const UTerAnimNotifyState_WeaponScar* Source,
	const FAnimNotifyEventReference& EventReference) const
{
	const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	return ScarNotifySource.Get() == Source && ScarNotifyInstanceId == EventReference.GetNotifyInstanceID() &&
		ScarNotifyMontageId == (Context ? Context->MontageInstanceID : INDEX_NONE);
}

void UTerWeaponScarComponent::BeginNotifyScar(UTerAnimNotifyState_WeaponScar* Source,
	USkeletalMeshComponent* Mesh, USceneComponent* WeaponMesh, const FAnimNotifyEventReference& EventReference)
{
	if (!Source || !Mesh || !WeaponMesh || !bEnabled || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	ClearNotifyScar();
	EndScar(AttackScarHandle);
	AttackScarHandle = INDEX_NONE;
	ScarNotifySource = Source;
	ScarNotifyMesh = Mesh;
	ScarNotifyWeaponMesh = WeaponMesh;
	ScarNotifyInstanceId = EventReference.GetNotifyInstanceID();
	const auto* Context = EventReference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	ScarNotifyMontageId = Context ? Context->MontageInstanceID : INDEX_NONE;
	SampleNotifyScar();
	SetComponentTickEnabled(true);
}

void UTerWeaponScarComponent::UpdateNotifyScar(const UTerAnimNotifyState_WeaponScar* Source,
	const FAnimNotifyEventReference& EventReference)
{
	if (MatchesScarNotify(Source, EventReference))
	{
		SampleNotifyScar();
	}
}

void UTerWeaponScarComponent::EndNotifyScar(const UTerAnimNotifyState_WeaponScar* Source,
	const FAnimNotifyEventReference& EventReference)
{
	if (!MatchesScarNotify(Source, EventReference))
	{
		return;
	}
	if (NotifyScarHandle != INDEX_NONE && UAnimNotifyLibrary::NotifyStateReachedEnd(EventReference))
	{
		SampleNotifyScar();
	}
	ClearNotifyScar();
}

void UTerWeaponScarComponent::SampleNotifyScar()
{
	if (!bEnabled)
	{
		return;
	}
	const UTerAnimNotifyState_WeaponScar* Source = ScarNotifySource.Get();
	USceneComponent* WeaponMesh = ScarNotifyWeaponMesh.Get();
	USkeletalMeshComponent* Mesh = ScarNotifyMesh.Get();
	AActor* Owner = Mesh ? Mesh->GetOwner() : nullptr;
	if (!Source || !WeaponMesh || !Owner || !WeaponMesh->DoesSocketExist(Source->TipSocket))
	{
		ClearNotifyScar();
		return;
	}
	if (NotifyScarHandle == INDEX_NONE || NotifyScarHandle != ActiveScarHandle)
	{
		// Do not take over a stream explicitly started through the public API.
		if (ActiveScarHandle != INDEX_NONE) return;
		NotifyScarHandle = BeginScar(Source->ScarMaterial);
	}
	WeaponMesh->UpdateComponentToWorld();
	const FVector Tip = WeaponMesh->GetSocketTransform(Source->TipSocket, RTS_World).TransformPosition(Source->TipOffset);
	const FVector RayStart = Owner->GetActorLocation() + FVector::UpVector * RayOriginHeightOffset;
	const FVector End = Tip + (Tip - RayStart).GetSafeNormal() * FMath::Max(TipExtension, 0.0f);
	UpdateScar(NotifyScarHandle, RayStart, End);
}

void UTerWeaponScarComponent::ClearNotifyScar()
{
	EndScar(NotifyScarHandle);
	NotifyScarHandle = INDEX_NONE;
	ScarNotifySource.Reset();
	ScarNotifyMesh.Reset();
	ScarNotifyWeaponMesh.Reset();
	ScarNotifyInstanceId = INDEX_NONE;
	ScarNotifyMontageId = INDEX_NONE;
}

void UTerWeaponScarComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer || !DecalMaterial)
	{
		return;
	}
	MaxScars = FMath::Clamp(MaxScars, 1, 32);
	MaxPointsPerScar = FMath::Clamp(MaxPointsPerScar, 4, 256);
	Lifetime = FMath::Max(Lifetime, 0.1f);
	FadeDuration = FMath::Clamp(FadeDuration, 0.01f, Lifetime);
	PendingPoints.Reserve(FMath::CeilToInt(FMath::Max(MinScarLength, 0.0f) / FMath::Max(SampleDistance, 0.1f)) + 2);
	Strips.SetNum(MaxScars);
	CachedMaterials.Reserve(MaxScars);
	for (FTerWeaponScarStrip& Strip : Strips)
	{
		Strip.Points.Reserve(FMath::Max(2, (MaxPointsPerScar - 1) / 3 + 1));
		Strip.Decal = NewObject<UDecalComponent>(GetOwner());
		Strip.Decal->SetMobility(EComponentMobility::Movable);
		Strip.Decal->SetAbsolute(true, true, true);
		Strip.Decal->SetVisibility(false);
		Strip.Decal->RegisterComponent();
		Strip.Material = UMaterialInstanceDynamic::Create(DecalMaterial, this);
		Strip.Decal->SetDecalMaterial(Strip.Material);
	}
}

void UTerWeaponScarComponent::SetAttackTrace(UTerAttackTraceComponent* InAttackTrace)
{
	if (AttackTrace.Get() == InAttackTrace)
	{
		return;
	}
	if (UTerAttackTraceComponent* Previous = AttackTrace.Get())
	{
		Previous->OnTraceStarted.RemoveAll(this);
		Previous->OnBladeSampled.RemoveAll(this);
		Previous->OnTraceEnded.RemoveAll(this);
	}
	ClearNotifyScar();
	HandleAttackEnded();
	AttackTrace = InAttackTrace;
	if (InAttackTrace)
	{
		InAttackTrace->OnTraceStarted.AddUObject(this, &ThisClass::HandleAttackStarted);
		InAttackTrace->OnBladeSampled.AddUObject(this, &ThisClass::HandleBladeSampled);
		InAttackTrace->OnTraceEnded.AddUObject(this, &ThisClass::HandleAttackEnded);
	}
	SetComponentTickEnabled(GetNetMode() != NM_DedicatedServer &&
		(ActiveScarHandle != INDEX_NONE || ScarNotifySource.IsValid() ||
			Strips.ContainsByPredicate([](const FTerWeaponScarStrip& Strip) { return Strip.bActive; })));
}

void UTerWeaponScarComponent::HandleAttackStarted(const FVector&, const FVector&)
{
	const UTerAttackTraceComponent* Trace = AttackTrace.Get();
	if (ScarNotifySource.IsValid() || (Trace && Trace->IsScarSuppressed()))
	{
		EndScar(AttackScarHandle);
		AttackScarHandle = INDEX_NONE;
		return;
	}
	AttackScarHandle = BeginScar(Trace ? Trace->GetScarMaterial() : nullptr);
}

void UTerWeaponScarComponent::HandleAttackEnded()
{
	EndScar(AttackScarHandle);
	AttackScarHandle = INDEX_NONE;
}

void UTerWeaponScarComponent::HandleBladeSampled(const FVector&, const FVector& Tip)
{
	if (AttackScarHandle == INDEX_NONE || AttackScarHandle != ActiveScarHandle)
	{
		return;
	}
	UTerAttackTraceComponent* Trace = AttackTrace.Get();
	AActor* TraceOwner = Trace ? Trace->GetOwner() : nullptr;
	if (!TraceOwner)
	{
		HandleAttackEnded();
		return;
	}
	const FVector RayStart = TraceOwner->GetActorLocation() + FVector::UpVector * RayOriginHeightOffset;
	const FVector ExtendedTip = Tip + (Tip - RayStart).GetSafeNormal() * FMath::Max(TipExtension, 0.0f);
	// Reuse every evaluated animation pose, even when several arrive in one rendered frame.
	UpdateScarSample(AttackScarHandle, RayStart, ExtendedTip, true);
}

void UTerWeaponScarComponent::ProcessBladeFrame(const FVector& RayStart, const FVector& Tip,
	const double Time, const bool bStarting, const bool bDensePoseSample)
{
	const double Movement = bStarting ? 0.0 : FMath::Max(FVector::Distance(PreviousRayStart, RayStart),
		FVector::Distance(PreviousTip, Tip));
	// Dense attack poses already describe the curved path. Subdivide them only for spatial travel.
	const int32 Minimum = bDensePoseSample ? 1 : FMath::Clamp(BladeSamplesPerUpdate, 2, 8) - 1;
	const int32 Limit = FMath::Max(Minimum, FMath::Clamp(MaxBladeSubsteps, 1, 32));
	const int32 Steps = bStarting ? 1 : FMath::Clamp(FMath::CeilToInt(FMath::Min(
		Movement / FMath::Max(MaxBladeSampleTravel, 1.0f), double(Limit))), Minimum, Limit);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerWeaponScarContact), true, GetOwner());
	if (AActor* Owner = GetOwner())
	{
		Params.AddIgnoredActor(Owner->GetOwner());
	}
	const FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	for (int32 Step = 1; Step <= Steps; ++Step)
	{
		const double Alpha = double(Step) / Steps;
		const FVector Start = bStarting ? RayStart : FMath::Lerp(PreviousRayStart, RayStart, Alpha);
		const FVector End = bStarting ? Tip : FMath::Lerp(PreviousTip, Tip, Alpha);
		FHitResult Hit;
		bool bHit = GetWorld()->LineTraceSingleByObjectType(Hit, Start, End, Objects, Params);
		FHitResult MonsterHit;
		if (FindMonsterContact(Start, End, Params, bHit ? Hit.Time : 1.0f, MonsterHit) &&
			(!bHit || MonsterHit.Time < Hit.Time))
		{
			Hit = MonsterHit;
			bHit = true;
		}
		UPrimitiveComponent* Surface = Hit.GetComponent();
		if (bHit && !Hit.bStartPenetrating && !Hit.ImpactNormal.IsNearlyZero() &&
			IsValid(Surface) && (Surface->GetMobility() == EComponentMobility::Static ||
				(Surface->IsA<USkeletalMeshComponent>() && !Hit.BoneName.IsNone())))
		{
			AppendContact(Hit, bStarting ? Time : FMath::Lerp(PreviousSampleTime, Time, Alpha));
			UpdateSparks(Hit);
		}
		else
		{
			FinishContact();
		}
	}
	PreviousRayStart = RayStart;
	PreviousTip = Tip;
	PreviousSampleTime = Time;
}

bool UTerWeaponScarComponent::FindMonsterContact(const FVector& Start, const FVector& End,
	const FCollisionQueryParams& Params, const float MaxTime, FHitResult& OutHit)
{
	// A monster beyond the nearest wall cannot win this contact; exclude it from both queries.
	if (MaxTime <= 0.0f) return false;
	const FVector TraceEnd = FMath::Lerp(Start, End, double(MaxTime));
	FCollisionQueryParams MeshParams = Params;
	MeshParams.bTraceComplex = false;
	const FCollisionObjectQueryParams Objects(TerObjectType::Enemy);
	MonsterQueryHits.Reset();
	GetWorld()->LineTraceMultiByObjectType(MonsterQueryHits, Start, TraceEnd, Objects, MeshParams);
	TArray<USkeletalMeshComponent*, TInlineAllocator<8>> CheckedMeshes;
	bool bFound = false;
	for (const FHitResult& Candidate : MonsterQueryHits)
	{
		AActor* Actor = Candidate.GetActor();
		ACharacter* Character = Cast<ACharacter>(Actor);
		USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() :
			Actor ? Actor->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
		if (!IsValid(Mesh))
		{
			continue;
		}
		// Hurtboxes cover armor that the coarse PhysicsAsset can miss. Keep the decal on the mesh's bone.
		const UAIHurtboxComponent* Hurtbox = Cast<UAIHurtboxComponent>(Candidate.GetComponent());
		if (Hurtbox && Hurtbox->GetAttachParent() == Mesh && !Candidate.bStartPenetrating &&
			!Candidate.ImpactNormal.IsNearlyZero())
		{
			const FName BoneName = Mesh->GetSocketBoneName(Hurtbox->GetAttachSocketName());
			if (Mesh->GetBoneIndex(BoneName) != INDEX_NONE && (!bFound || Candidate.Time < OutHit.Time))
			{
				OutHit = Candidate;
				OutHit.Component = Mesh;
				OutHit.BoneName = BoneName;
				bFound = true;
			}
		}
		if (CheckedMeshes.Contains(Mesh))
		{
			continue;
		}
		CheckedMeshes.Add(Mesh);
		FHitResult Hit;
		if (Mesh->LineTraceComponent(Hit, Start, TraceEnd, MeshParams) && !Hit.bStartPenetrating &&
			!Hit.ImpactNormal.IsNearlyZero() && Mesh->GetBoneIndex(Hit.BoneName) != INDEX_NONE &&
			(!bFound || Hit.Time < OutHit.Time))
		{
			OutHit = Hit;
			bFound = true;
		}
	}
	if (bFound)
	{
		// Keep Time in the original ray's domain for the wall comparison above.
		OutHit.Time *= MaxTime;
		OutHit.TraceEnd = End;
	}
	return bFound;
}

FTransform UTerWeaponScarComponent::GetSurfaceTransform(UPrimitiveComponent* Surface, const FName BoneName) const
{
	FTransform Transform = Surface->GetSocketTransform(BoneName, RTS_World);
	Transform.SetScale3D(FVector::OneVector);
	return Transform;
}

bool UTerWeaponScarComponent::ProjectContact(UPrimitiveComponent* Surface, const FVector& Position,
	const FVector& Normal, FHitResult& Hit) const
{
	const float Probe = FMath::Max(Width * 4.0f, 1.0f);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(TerWeaponScarProjection), true);
	return Surface->LineTraceComponent(Hit, Position + Normal * Probe, Position - Normal * Probe, Params) &&
		!Hit.bStartPenetrating && FVector::DotProduct(Hit.ImpactNormal, Normal) >= 0.5f;
}

void UTerWeaponScarComponent::AppendContact(const FHitResult& Hit, const double PointTime)
{
	const FName BoneName = Hit.GetComponent()->IsA<USkeletalMeshComponent>() ? Hit.BoneName : NAME_None;
	FTerWeaponScarPoint Point;
	Point.Position = Hit.ImpactPoint;
	Point.Normal = Hit.ImpactNormal.GetSafeNormal();
	Point.Time = PointTime;
	if (!BoneName.IsNone())
	{
		const FTransform Transform = GetSurfaceTransform(Hit.GetComponent(), BoneName);
		Point.Position = Transform.InverseTransformPosition(Point.Position);
		Point.Normal = Transform.InverseTransformVectorNoScale(Point.Normal).GetSafeNormal();
	}
	if (bHasContact && CurrentSurface.Get() == Hit.GetComponent() && CurrentBoneName != BoneName &&
		!CurrentBoneName.IsNone() && !BoneName.IsNone())
	{
		const FTransform PreviousTransform = GetSurfaceTransform(Hit.GetComponent(), CurrentBoneName);
		const FTransform NextTransform = GetSurfaceTransform(Hit.GetComponent(), BoneName);
		auto RebasePoint = [&PreviousTransform, &NextTransform](FTerWeaponScarPoint& Contact)
		{
			Contact.Position = NextTransform.InverseTransformPosition(PreviousTransform.TransformPosition(Contact.Position));
			Contact.Normal = NextTransform.InverseTransformVectorNoScale(
				PreviousTransform.TransformVectorNoScale(Contact.Normal)).GetSafeNormal();
		};
		RebasePoint(LastContact);
		LastDirection = NextTransform.InverseTransformVectorNoScale(
			PreviousTransform.TransformVectorNoScale(LastDirection)).GetSafeNormal();
		if (CurrentStrip != INDEX_NONE)
		{
			// Keep the completed decal on its bone; share its endpoint with the next bone's strip.
			CurrentStrip = INDEX_NONE;
			PendingPoints.Reset();
			PendingPoints.Add(LastContact);
			PendingLength = 0.0;
		}
		else
		{
			for (FTerWeaponScarPoint& Pending : PendingPoints)
			{
				RebasePoint(Pending);
			}
		}
		CurrentBoneName = BoneName;
	}
	const FVector Delta = Point.Position - LastContact.Position;
	const double Distance = Delta.Size();
	const bool bSeparated = bHasContact && (CurrentSurface.Get() != Hit.GetComponent() || CurrentBoneName != BoneName ||
		Distance > MaxConnectionDistance || FVector::DotProduct(LastContact.Normal, Point.Normal) < 0.5f);
	if (!bSeparated && bHasContact && Distance < FMath::Max(SampleDistance, 0.1f))
	{
		return;
	}
	const double TurnLimit = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(MaxTurnAngle, 1.0f, 180.0f)));
	if (bSeparated || (bHasContact && !LastDirection.IsNearlyZero() &&
		FVector::DotProduct(Delta.GetSafeNormal(), LastDirection) < TurnLimit))
	{
		FinishContact();
	}
	if (!bHasContact)
	{
		LastContact = Point;
		CurrentSurface = Hit.GetComponent();
		CurrentBoneName = BoneName;
		bHasContact = true;
		LastDirection = FVector::ZeroVector;
		PendingPoints.Add(Point);
		return;
	}
	FHitResult Midpoint;
	if (CurrentBoneName.IsNone() && !ProjectContact(CurrentSurface.Get(), (LastContact.Position + Point.Position) * 0.5f,
		(LastContact.Normal + Point.Normal).GetSafeNormal(), Midpoint))
	{
		FinishContact();
		LastContact = Point;
		CurrentSurface = Hit.GetComponent();
		CurrentBoneName = BoneName;
		bHasContact = true;
		PendingPoints.Add(Point);
		return;
	}
	if (CurrentStrip == INDEX_NONE)
	{
		PendingLength += Distance;
		PendingPoints.Add(Point);
		if (PendingLength >= FMath::Max(MinScarLength, 0.0f))
		{
			for (const FTerWeaponScarPoint& Pending : PendingPoints)
			{
				AddStripPoint(Pending);
			}
			PendingPoints.Reset();
		}
	}
	else
	{
		AddStripPoint(Point);
	}
	const FVector Direction = Delta.GetSafeNormal();
	LastDirection = LastDirection.IsNearlyZero() ? Direction : (LastDirection + Direction).GetSafeNormal();
	LastContact = Point;
}

void UTerWeaponScarComponent::AddStripPoint(const FTerWeaponScarPoint& Point)
{
	if (CurrentStrip == INDEX_NONE)
	{
		CurrentStrip = AcquireStrip(Point.Position, Point.Time);
	}
	const int32 MaxControls = FMath::Max(2, (MaxPointsPerScar - 1) / 3 + 1);
	if (Strips[CurrentStrip].Points.Num() >= MaxControls)
	{
		const FTerWeaponScarPoint Tail = Strips[CurrentStrip].Points.Last();
		CurrentStrip = AcquireStrip(Tail.Position, Tail.Time);
		Strips[CurrentStrip].Points.Add(Tail);
	}
	FTerWeaponScarStrip& Strip = Strips[CurrentStrip];
	Strip.Points.Add(Point);
	Strip.LastPointTime = Point.Time;
	Strip.bDirty = true;
}

int32 UTerWeaponScarComponent::AcquireStrip(const FVector& Position, const double PointTime)
{
	int32 Index = INDEX_NONE;
	for (int32 Candidate = 0; Candidate < Strips.Num(); ++Candidate)
	{
		if (Candidate == CurrentStrip && Strips.Num() > 1)
		{
			continue;
		}
		if (!Strips[Candidate].bActive)
		{
			Index = Candidate;
			break;
		}
		if (Index == INDEX_NONE || Strips[Candidate].LastPointTime < Strips[Index].LastPointTime)
		{
			Index = Candidate;
		}
	}
	FTerWeaponScarStrip& Strip = Strips[Index];
	Strip.Decal->SetVisibility(false);
	TerWeaponScarPrivate::ReleaseReceiverMask(Strip);
	Strip.bActive = true;
	Strip.bDirty = true;
	Strip.Points.Reset();
	Strip.Surface = CurrentSurface;
	Strip.BoneName = CurrentBoneName;
	Strip.Lifetime = ActiveLifetime;
	Strip.FadeDuration = ActiveFadeDuration;
	SetStripMaterial(Strip, ActiveScarMaterial.Get());
	float UseWorldTime = 0.0f;
	Strip.bUsesShaderTime = ActiveScarMaterial->GetScalarParameterValue(
		FMaterialParameterInfo(TerWeaponScarPrivate::UseWorldTime), UseWorldTime);
	const bool bMaskReceiver = !Strip.BoneName.IsNone();
	Strip.ReceiverStencil = bMaskReceiver ? TerWeaponScarPrivate::AcquireReceiverMask(Strip.Surface.Get()) : 0;
	Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::UseReceiverMask, bMaskReceiver ? 1.0f : 0.0f);
	Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::ReceiverStencil, Strip.ReceiverStencil);
	Strip.Decal->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Strip.Decal->SetAbsolute(true, true, true);
	if (!Strip.BoneName.IsNone())
	{
		Strip.Decal->SetAbsolute(false, false, true);
		Strip.Decal->AttachToComponent(Strip.Surface.Get(), FAttachmentTransformRules::KeepWorldTransform, Strip.BoneName);
	}
	Strip.StartTime = PointTime;
	Strip.LastPointTime = PointTime;
	Strip.Decal->SetWorldTransform(FTransform(Position));
	Strip.Decal->SetVisibility(false);
	Strip.LastFade = 1.0f;
	if (Strip.bUsesShaderTime)
	{
		Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::UseWorldTime, 1.0f);
		Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::StartTime, PointTime);
		Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::EndTime, PointTime + Strip.Lifetime);
		Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::FadeDuration, Strip.FadeDuration);
	}
	else
	{
		// Existing custom materials without the world-time contract still receive Age/ScarFade.
		Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::ScarFade, Strip.LastFade);
		Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::Age, GetWorld()->GetTimeSeconds() - PointTime);
	}
	return Index;
}

void UTerWeaponScarComponent::SetStripMaterial(FTerWeaponScarStrip& Strip, UMaterialInterface* Material)
{
	if (Strip.Material && Strip.Material->Parent == Material)
	{
		return;
	}
	for (TObjectPtr<UMaterialInstanceDynamic>& Cached : CachedMaterials)
	{
		if (Cached->Parent == Material)
		{
			Swap(Cached, Strip.Material);
			Strip.Decal->SetDecalMaterial(Strip.Material);
			return;
		}
	}
	UMaterialInstanceDynamic* Replacement = UMaterialInstanceDynamic::Create(Material, this);
	if (Strip.Material)
	{
		if (CachedMaterials.Num() >= MaxScars)
		{
			CachedMaterials.RemoveAt(0, 1, EAllowShrinking::No);
		}
		CachedMaterials.Add(Strip.Material);
	}
	Strip.Material = Replacement;
	Strip.Decal->SetDecalMaterial(Replacement);
}

void UTerWeaponScarComponent::RebuildDecal(FTerWeaponScarStrip& Strip)
{
	if (!Strip.Surface.IsValid() || Strip.Points.Num() < 2)
	{
		Strip.Decal->SetVisibility(false);
		return;
	}
	const FVector First = Strip.Points[0].Position;
	const FVector Last = Strip.Points.Last().Position;
	FVector Normal = FVector::ZeroVector;
	for (const FTerWeaponScarPoint& Point : Strip.Points)
	{
		Normal += Point.Normal;
	}
	Normal.Normalize();
	const FVector Chord = FVector::VectorPlaneProject(Last - First, Normal);
	const double Length = Chord.Size();
	if (Normal.IsNearlyZero() || Length < FMath::Max(MinScarLength, 0.1f))
	{
		Strip.Decal->SetVisibility(false);
		return;
	}
	const FVector Direction = Chord / Length;
	const FVector Side = FVector::CrossProduct(Normal, Direction).GetSafeNormal();
	double BendSum = 0.0;
	double WeightSum = 0.0;
	for (const FTerWeaponScarPoint& Point : Strip.Points)
	{
		const double U = FMath::Clamp(FVector::DotProduct(Point.Position - First, Direction) / Length, 0.0, 1.0);
		const double Weight = FMath::Sin(UE_PI * U);
		BendSum += FVector::DotProduct(Point.Position - First, Side) * Weight;
		WeightSum += Weight * Weight;
	}
	const double BendDistance = WeightSum > UE_SMALL_NUMBER ? BendSum / WeightSum : 0.0;
	const double ScarWidth = FMath::Max(Width, 0.1f);
	const double Span = FMath::Max(ScarWidth * 8.0, FMath::Abs(BendDistance) * 4.0 + ScarWidth * 4.0);
	const double Bend = FMath::Clamp(BendDistance / Span, -0.35, 0.35);
	// The material's endpoints are at V = 0.5 - Bend / 2; U follows decal local Z.
	const FVector Center = (First + Last) * 0.5 + Side * (Bend * Span * 0.5) + Normal * SurfaceOffset;
	const float Depth = Strip.BoneName.IsNone() ? DecalProjectionDepth : MonsterDecalProjectionDepth;
	Strip.Decal->DecalSize = FVector(FMath::Max(Depth, 0.1f) * 0.5f, Span * 0.5, Length * 0.5);
	FTransform Transform(FRotationMatrix::MakeFromXZ(-Normal, Direction).ToQuat(), Center);
	if (!Strip.BoneName.IsNone())
	{
		Transform *= GetSurfaceTransform(Strip.Surface.Get(), Strip.BoneName);
	}
	Strip.Decal->SetWorldTransform(Transform);
	Strip.Decal->MarkRenderStateDirty();
	Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::Bend, Bend);
	Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::Width, ScarWidth / (2.0 * Span));
	if (Strip.bUsesShaderTime)
	{
		Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::EndTime, Strip.LastPointTime + Strip.Lifetime);
	}
	Strip.Decal->SetVisibility(true);
}

void UTerWeaponScarComponent::UpdateSparks(const FHitResult& Hit)
{
	if (!SparkSystem)
	{
		return;
	}
	if (!IsValid(Sparks))
	{
		Sparks = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, SparkSystem, Hit.ImpactPoint,
			FRotationMatrix::MakeFromZ(Hit.ImpactNormal).Rotator(), FVector::OneVector,
			false, false, ENCPoolMethod::None, false);
	}
	if (Sparks)
	{
		Sparks->SetWorldLocationAndRotation(Hit.ImpactPoint + Hit.ImpactNormal * SurfaceOffset,
			FRotationMatrix::MakeFromZ(Hit.ImpactNormal).Rotator());
		if (!Sparks->IsActive())
		{
			Sparks->Activate(true);
		}
	}
}

void UTerWeaponScarComponent::FinishContact()
{
	CurrentStrip = INDEX_NONE;
	CurrentSurface.Reset();
	CurrentBoneName = NAME_None;
	PendingPoints.Reset();
	PendingLength = 0.0;
	bHasContact = false;
	LastDirection = FVector::ZeroVector;
	if (IsValid(Sparks))
	{
		Sparks->Deactivate();
	}
}

void UTerWeaponScarComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bEnabled)
	{
		ClearNotifyScar();
		EndScar(ActiveScarHandle);
	}
	if (ScarNotifySource.IsStale() || (ScarNotifySource.IsValid() &&
		(!ScarNotifyMesh.IsValid() || !ScarNotifyWeaponMesh.IsValid())))
	{
		ClearNotifyScar();
	}
	else if (ScarNotifySource.IsValid() && ScarNotifyMontageId != INDEX_NONE)
	{
		UAnimInstance* Anim = ScarNotifyMesh->GetAnimInstance();
		const FAnimMontageInstance* Instance = Anim ? Anim->GetMontageInstanceForID(ScarNotifyMontageId) : nullptr;
		if (!Instance || Instance->IsStopped()) ClearNotifyScar();
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (bHasContact && Now - LastContact.Time >= ActiveLifetime)
	{
		FinishContact();
	}
	bool bAnyActive = false;
	for (int32 Index = 0; Index < Strips.Num(); ++Index)
	{
		FTerWeaponScarStrip& Strip = Strips[Index];
		if (!Strip.bActive)
		{
			continue;
		}
		if (!Strip.Surface.IsValid() || Now - Strip.LastPointTime >= Strip.Lifetime)
		{
			Strip.bActive = false;
			Strip.Decal->SetVisibility(false);
			TerWeaponScarPrivate::ReleaseReceiverMask(Strip);
			Strip.Decal->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
			Strip.Decal->SetAbsolute(true, true, true);
			if (CurrentStrip == Index)
			{
				FinishContact();
			}
		}
		else
		{
			if (!Strip.bUsesShaderTime)
			{
				Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::Age, Now - Strip.StartTime);
				const float Fade = FMath::Clamp((Strip.Lifetime - (Now - Strip.LastPointTime)) / Strip.FadeDuration, 0.0, 1.0);
				if (Fade != Strip.LastFade)
				{
					Strip.Material->SetScalarParameterValue(TerWeaponScarPrivate::ScarFade, Fade);
					Strip.LastFade = Fade;
				}
			}
			if (Strip.bDirty)
			{
				RebuildDecal(Strip);
				Strip.bDirty = false;
			}
			bAnyActive = true;
		}
	}
	SetComponentTickEnabled(ActiveScarHandle != INDEX_NONE || ScarNotifySource.IsValid() || bAnyActive);
}

void UTerWeaponScarComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetAttackTrace(nullptr);
	ClearNotifyScar();
	EndScar(ActiveScarHandle);
	FinishContact();
	if (IsValid(Sparks))
	{
		Sparks->DestroyComponent();
		Sparks = nullptr;
	}
	for (FTerWeaponScarStrip& Strip : Strips)
	{
		TerWeaponScarPrivate::ReleaseReceiverMask(Strip);
		Strip.Decal->DestroyComponent();
	}
	Strips.Reset();
	CachedMaterials.Reset();
	MonsterQueryHits.Empty();
	Super::EndPlay(EndPlayReason);
}
