#include "TransformMotion/TerWeaponScarComponent.h"

#include "CollisionQueryParams.h"
#include "Components/DecalComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Player/Combat/AttackTrace/TerAttackTraceComponent.h"
#include "Physics/TerPhysics.h"
#include "UObject/ConstructorHelpers.h"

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
		Previous->OnTraceEnded.RemoveAll(this);
	}
	bAttackActive = false;
	bPendingAttackEnd = false;
	FinishContact();
	AttackTrace = InAttackTrace;
	WeaponMesh = InAttackTrace ? InAttackTrace->GetWeaponMesh() : nullptr;
	if (InAttackTrace)
	{
		InAttackTrace->OnTraceStarted.AddUObject(this, &ThisClass::HandleAttackStarted);
		InAttackTrace->OnTraceEnded.AddUObject(this, &ThisClass::HandleAttackEnded);
	}
	SetComponentTickEnabled(GetNetMode() != NM_DedicatedServer);
}

void UTerWeaponScarComponent::HandleAttackStarted(const FVector&, const FVector& Tip)
{
	FinishContact();
	bPendingAttackEnd = false;
	USceneComponent* Mesh = WeaponMesh.Get();
	UTerAttackTraceComponent* Trace = AttackTrace.Get();
	AActor* TraceOwner = Trace ? Trace->GetOwner() : nullptr;
	if (!Mesh || !TraceOwner || !bEnabled || Strips.IsEmpty())
	{
		return;
	}
	const FTransform Transform = Mesh->GetComponentTransform();
	LocalTip = Transform.InverseTransformPosition(Tip);
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector RayStart = TraceOwner->GetActorLocation() + FVector::UpVector * RayOriginHeightOffset;
	bAttackActive = true;
	ProcessBladeFrame(RayStart, Tip, Now, true);
	SetComponentTickEnabled(true);
}

void UTerWeaponScarComponent::HandleAttackEnded()
{
	if (bAttackActive && bEnabled)
	{
		bPendingAttackEnd = true;
		SetComponentTickEnabled(true);
		return;
	}
	bAttackActive = false;
	FinishContact();
}

void UTerWeaponScarComponent::SampleBlade()
{
	USceneComponent* Mesh = WeaponMesh.Get();
	UTerAttackTraceComponent* Trace = AttackTrace.Get();
	AActor* TraceOwner = Trace ? Trace->GetOwner() : nullptr;
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Mesh || !TraceOwner)
	{
		bAttackActive = false;
		FinishContact();
		return;
	}
	Mesh->UpdateComponentToWorld();
	const FTransform Transform = Mesh->GetComponentTransform();
	const FVector RayStart = TraceOwner->GetActorLocation() + FVector::UpVector * RayOriginHeightOffset;
	const FVector Tip = Transform.TransformPosition(LocalTip);
	if (Now <= PreviousSampleTime && RayStart.Equals(PreviousRayStart) && Tip.Equals(PreviousTip))
	{
		return;
	}
	ProcessBladeFrame(RayStart, Tip, Now);
}

void UTerWeaponScarComponent::ProcessBladeFrame(const FVector& RayStart, const FVector& Tip,
	const double Time, const bool bStarting)
{
	const double Movement = bStarting ? 0.0 : FMath::Max(FVector::Distance(PreviousRayStart, RayStart),
		FVector::Distance(PreviousTip, Tip));
	const int32 Minimum = FMath::Clamp(BladeSamplesPerUpdate, 2, 8) - 1;
	const int32 Limit = FMath::Max(Minimum, FMath::Clamp(MaxBladeSubsteps, 1, 32));
	const int32 Steps = bStarting ? 1 : FMath::Clamp(FMath::CeilToInt(FMath::Min(
		Movement / FMath::Max(MaxBladeSampleTravel, 1.0f), double(Limit))), Minimum, Limit);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerWeaponScarContact), true, GetOwner());
	if (UTerAttackTraceComponent* Trace = AttackTrace.Get())
	{
		Params.AddIgnoredActor(Trace->GetOwner());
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
		if (FindMonsterContact(Start, End, Params, MonsterHit) && (!bHit || MonsterHit.Time < Hit.Time))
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
	const FCollisionQueryParams& Params, FHitResult& OutHit) const
{
	FCollisionQueryParams MeshParams = Params;
	MeshParams.bTraceComplex = false;
	const FCollisionObjectQueryParams Objects(TerObjectType::Enemy);
	TArray<FHitResult> Candidates;
	GetWorld()->LineTraceMultiByObjectType(Candidates, Start, End, Objects, MeshParams);
	TArray<USkeletalMeshComponent*, TInlineAllocator<8>> CheckedMeshes;
	bool bFound = false;
	for (const FHitResult& Candidate : Candidates)
	{
		AActor* Actor = Candidate.GetActor();
		ACharacter* Character = Cast<ACharacter>(Actor);
		USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() :
			Actor ? Actor->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
		if (!IsValid(Mesh) || CheckedMeshes.Contains(Mesh))
		{
			continue;
		}
		CheckedMeshes.Add(Mesh);
		FHitResult Hit;
		if (Mesh->LineTraceComponent(Hit, Start, End, MeshParams) && !Hit.bStartPenetrating &&
			!Hit.ImpactNormal.IsNearlyZero() && Mesh->GetBoneIndex(Hit.BoneName) != INDEX_NONE &&
			(!bFound || Hit.Time < OutHit.Time))
		{
			OutHit = Hit;
			bFound = true;
		}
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
	Strip.bActive = true;
	Strip.bDirty = true;
	Strip.Points.Reset();
	Strip.Surface = CurrentSurface;
	Strip.BoneName = CurrentBoneName;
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
	Strip.Material->SetScalarParameterValue(TEXT("ScarFade"), 1.0f);
	Strip.Material->SetScalarParameterValue(TEXT("Age"), GetWorld()->GetTimeSeconds() - PointTime);
	return Index;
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
	Strip.Material->SetScalarParameterValue(TEXT("Bend"), Bend);
	Strip.Material->SetScalarParameterValue(TEXT("Width"), ScarWidth / (2.0 * Span));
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
		bAttackActive = false;
		bPendingAttackEnd = false;
		FinishContact();
	}
	if (bAttackActive)
	{
		SampleBlade();
	}
	if (bPendingAttackEnd)
	{
		bAttackActive = false;
		bPendingAttackEnd = false;
		FinishContact();
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (bHasContact && Now - LastContact.Time >= Lifetime)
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
		if (!Strip.Surface.IsValid() || Now - Strip.LastPointTime >= Lifetime)
		{
			Strip.bActive = false;
			Strip.Decal->SetVisibility(false);
			Strip.Decal->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
			Strip.Decal->SetAbsolute(true, true, true);
			if (CurrentStrip == Index)
			{
				FinishContact();
			}
		}
		else
		{
			Strip.Material->SetScalarParameterValue(TEXT("Age"), Now - Strip.StartTime);
			const float Fade = FMath::Clamp((Lifetime - (Now - Strip.LastPointTime)) / FadeDuration, 0.0, 1.0);
			Strip.Material->SetScalarParameterValue(TEXT("ScarFade"), Fade);
			if (Strip.bDirty)
			{
				RebuildDecal(Strip);
				Strip.bDirty = false;
			}
			bAnyActive = true;
		}
	}
	SetComponentTickEnabled(AttackTrace.IsValid() || bAnyActive);
}

void UTerWeaponScarComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetAttackTrace(nullptr);
	FinishContact();
	if (IsValid(Sparks))
	{
		Sparks->DestroyComponent();
		Sparks = nullptr;
	}
	for (FTerWeaponScarStrip& Strip : Strips)
	{
		Strip.Decal->DestroyComponent();
	}
	Strips.Reset();
	Super::EndPlay(EndPlayReason);
}
