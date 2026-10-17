#include "TransformMotion/TerWeaponScarComponent.h"

#include "CollisionQueryParams.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Player/Combat/AttackTrace/TerAttackTraceComponent.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

UTerWeaponScarComponent::UTerWeaponScarComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
		TEXT("/Game/Ter/Player/Combat/WeaponScar/M_WeaponScar.M_WeaponScar"));
	ScarMaterial = Material.Object;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> SparkEffect(
		TEXT("/Game/Ter/Player/Combat/WeaponScar/NS_WeaponScarSparks.NS_WeaponScarSparks"));
	SparkSystem = SparkEffect.Object;
}

void UTerWeaponScarComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer || !ScarMaterial)
	{
		return;
	}
	MaxScars = FMath::Clamp(MaxScars, 1, 32);
	MaxPointsPerScar = FMath::Clamp(MaxPointsPerScar, 4, 256);
	Lifetime = FMath::Max(Lifetime, 0.1f);
	FadeDuration = FMath::Clamp(FadeDuration, 0.01f, Lifetime);
	PendingPoints.Reserve(FMath::CeilToInt(FMath::Max(MinScarLength, 0.0f) / FMath::Max(SampleDistance, 0.1f)) + 2);
	const int32 VertexCount = MaxPointsPerScar * 2;
	TArray<int32> Triangles;
	Triangles.Reserve((MaxPointsPerScar - 1) * 6);
	for (int32 Index = 0; Index < MaxPointsPerScar - 1; ++Index)
	{
		const int32 Vertex = Index * 2;
		Triangles.Append({Vertex, Vertex + 2, Vertex + 1, Vertex + 1, Vertex + 2, Vertex + 3});
	}
	Strips.SetNum(MaxScars);
	for (FTerWeaponScarStrip& Strip : Strips)
	{
		Strip.Mesh = NewObject<UProceduralMeshComponent>(GetOwner());
		Strip.Mesh->SetMobility(EComponentMobility::Movable);
		Strip.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Strip.Mesh->SetGenerateOverlapEvents(false);
		Strip.Mesh->SetCastShadow(false);
		Strip.Mesh->SetVisibility(false);
		Strip.Mesh->SetAbsolute(true, true, true);
		Strip.Mesh->RegisterComponent();
		Strip.Points.Reserve(FMath::Max(2, (MaxPointsPerScar - 1) / 3 + 1));
		Strip.RenderPoints.Reserve(MaxPointsPerScar);
		Strip.RenderWidths.Init(-1.0f, MaxPointsPerScar);
		Strip.Vertices.Init(FVector::ZeroVector, VertexCount);
		Strip.Normals.Init(FVector::UpVector, VertexCount);
		Strip.UVs.Init(FVector2D::ZeroVector, VertexCount);
		Strip.BirthTimes.Init(FVector2D::ZeroVector, VertexCount);
		Strip.Mesh->CreateMeshSection_LinearColor(0, Strip.Vertices, Triangles, Strip.Normals,
			Strip.UVs, Strip.BirthTimes, {}, {}, {}, {}, false);
		Strip.Material = UMaterialInstanceDynamic::Create(ScarMaterial, this);
		Strip.Material->SetScalarParameterValue(TEXT("Lifetime"), Lifetime);
		Strip.Material->SetScalarParameterValue(TEXT("FadeDuration"), FadeDuration);
		Strip.Mesh->SetMaterial(0, Strip.Material);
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
		const bool bHit = GetWorld()->LineTraceSingleByObjectType(Hit, Start, End, Objects, Params);
		UPrimitiveComponent* Surface = Hit.GetComponent();
		if (bHit && !Hit.bStartPenetrating && !Hit.ImpactNormal.IsNearlyZero() &&
			IsValid(Surface) && Surface->GetMobility() == EComponentMobility::Static)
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
	const FVector Delta = Hit.ImpactPoint - LastContact.Position;
	const double Distance = Delta.Size();
	const bool bSeparated = bHasContact && (CurrentSurface.Get() != Hit.GetComponent() ||
		Distance > MaxConnectionDistance || FVector::DotProduct(LastContact.Normal, Hit.ImpactNormal) < 0.5f);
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
	FTerWeaponScarPoint Point;
	Point.Position = Hit.ImpactPoint;
	Point.Normal = Hit.ImpactNormal.GetSafeNormal();
	Point.Time = PointTime;
	if (!bHasContact)
	{
		LastContact = Point;
		CurrentSurface = Hit.GetComponent();
		bHasContact = true;
		LastDirection = FVector::ZeroVector;
		PendingPoints.Add(Point);
		return;
	}
	FHitResult Midpoint;
	if (!ProjectContact(CurrentSurface.Get(), (LastContact.Position + Point.Position) * 0.5f,
		(LastContact.Normal + Point.Normal).GetSafeNormal(), Midpoint))
	{
		FinishContact();
		LastContact = Point;
		CurrentSurface = Hit.GetComponent();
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
	const int32 MaxControls = FMath::Max(2, (Strips[CurrentStrip].Vertices.Num() / 2 - 1) / 3 + 1);
	if (Strips[CurrentStrip].Points.Num() >= MaxControls)
	{
		FTerWeaponScarStrip& Previous = Strips[CurrentStrip];
		Previous.bTaperEnd = false;
		Previous.bDirty = true;
		const FTerWeaponScarPoint Tail = Previous.Points.Last();
		const FVector Direction = (Tail.Position - Previous.Points[Previous.Points.Num() - 2].Position).GetSafeNormal();
		const FVector Side = Previous.TrailingSide.IsNearlyZero()
			? FVector::CrossProduct(Tail.Normal, Direction).GetSafeNormal() : Previous.TrailingSide;
		CurrentStrip = AcquireStrip(Tail.Position, Tail.Time);
		FTerWeaponScarStrip& Next = Strips[CurrentStrip];
		Next.bTaperStart = false;
		Next.LeadingDirection = Direction;
		Next.LeadingSide = Side;
		Next.Points.Add(Tail);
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
	Strip.bTaperStart = Strip.bTaperEnd = true;
	Strip.Points.Reset();
	Strip.RenderPoints.Reset();
	Strip.RenderedControlCount = 0;
	for (float& RenderWidth : Strip.RenderWidths)
	{
		RenderWidth = -1.0f;
	}
	Strip.Surface = CurrentSurface;
	Strip.LeadingDirection = Strip.LeadingSide = FVector::ZeroVector;
	Strip.TrailingSide = FVector::ZeroVector;
	Strip.StartTime = PointTime;
	Strip.LastPointTime = PointTime;
	Strip.Mesh->SetWorldTransform(FTransform(Position));
	Strip.Mesh->SetVisibility(false);
	Strip.Material->SetScalarParameterValue(TEXT("ElapsedTime"), GetWorld()->GetTimeSeconds() - PointTime);
	return Index;
}

FVector UTerWeaponScarComponent::ProjectEdge(UPrimitiveComponent* Surface, const FVector& Position,
	const FVector& Normal) const
{
	FHitResult Hit;
	return ProjectContact(Surface, Position, Normal, Hit)
		? Hit.ImpactPoint + Hit.ImpactNormal * SurfaceOffset : Position + Normal * SurfaceOffset;
}

void UTerWeaponScarComponent::RebuildStrip(FTerWeaponScarStrip& Strip)
{
	UPrimitiveComponent* Surface = Strip.Surface.Get();
	if (!Surface || Strip.Points.Num() < 2)
	{
		Strip.Mesh->SetVisibility(false);
		return;
	}
	const int32 Count = Strip.Points.Num();
	const auto CurvePosition = [&Strip, Count, this](const int32 Index)
	{
		const FVector Position = Strip.Points[Index].Position;
		if (Index == 0 || Index == Count - 1)
		{
			return Position;
		}
		const FVector Average = (Strip.Points[Index - 1].Position + Position * 2.0f +
			Strip.Points[Index + 1].Position) * 0.25f;
		return Position + (Average - Position).GetClampedToMaxSize(FMath::Max(Width, 0.1f));
	};
	const int32 FirstSegment = FMath::Max(0, Strip.RenderedControlCount - 3);
	const int32 KeepPoints = FirstSegment * 3 + 1;
	if (FirstSegment == 0 || Strip.RenderPoints.Num() < KeepPoints)
	{
		Strip.RenderPoints.Reset();
		Strip.RenderPoints.Add(Strip.Points[0]);
	}
	else
	{
		Strip.RenderPoints.SetNum(KeepPoints, EAllowShrinking::No);
	}
	bool bProjectionFailed = false;
	for (int32 Segment = FirstSegment; Segment < Count - 1 && !bProjectionFailed; ++Segment)
	{
		const FTerWeaponScarPoint& A = Strip.Points[Segment];
		const FTerWeaponScarPoint& B = Strip.Points[Segment + 1];
		const FVector Start = CurvePosition(Segment);
		const FVector End = CurvePosition(Segment + 1);
		const float Length = FVector::Distance(Start, End);
		const FVector Incoming = Segment > 0 ? Start - CurvePosition(Segment - 1) :
			Strip.LeadingDirection.IsNearlyZero() ? End - Start : Strip.LeadingDirection * Length;
		const FVector Outgoing = Segment + 2 < Count ? CurvePosition(Segment + 2) - End : End - Start;
		const FVector StartDirection = (Incoming.GetSafeNormal() + (End - Start).GetSafeNormal()).GetSafeNormal();
		const FVector EndDirection = (Outgoing.GetSafeNormal() + (End - Start).GetSafeNormal()).GetSafeNormal();
		const FVector Control0 = Start + StartDirection * FMath::Min(Length, float(Incoming.Size())) / 3.0f;
		const FVector Control1 = End - EndDirection * FMath::Min(Length, float(Outgoing.Size())) / 3.0f;
		for (int32 Sample = 1; Sample <= 3; ++Sample)
		{
			const double Alpha = Sample / 3.0;
			FTerWeaponScarPoint Point;
			const FVector Linear = FMath::Lerp(A.Position, B.Position, Alpha);
			const double Beta = 1.0 - Alpha;
			const FVector Curve = Start * (Beta * Beta * Beta) + Control0 * (3.0 * Beta * Beta * Alpha) +
				Control1 * (3.0 * Beta * Alpha * Alpha) + End * (Alpha * Alpha * Alpha);
			Point.Normal = FMath::Lerp(A.Normal, B.Normal, Alpha).GetSafeNormal();
			FHitResult Hit;
			if (!ProjectContact(Surface, Linear + (Curve - Linear).GetClampedToMaxSize(FMath::Max(Width, 0.1f)), Point.Normal, Hit) &&
				!ProjectContact(Surface, Linear, Point.Normal, Hit))
			{
				bProjectionFailed = true;
				break;
			}
			Point.Position = Hit.ImpactPoint;
			Point.Normal = Hit.ImpactNormal;
			Point.Time = FMath::Lerp(A.Time, B.Time, Alpha);
			Strip.RenderPoints.Add(Point);
		}
	}
	Strip.RenderedControlCount = bProjectionFailed ? 0 : Count;
	if (Strip.RenderPoints.Num() < 2)
	{
		Strip.Mesh->SetVisibility(false);
		return;
	}
	float TotalLength = 0.0f;
	for (int32 Index = 1; Index < Strip.RenderPoints.Num(); ++Index)
	{
		TotalLength += FVector::Distance(Strip.RenderPoints[Index - 1].Position, Strip.RenderPoints[Index].Position);
	}
	if (Strip.bTaperStart && Strip.bTaperEnd && TotalLength < FMath::Max(MinScarLength, 0.0f))
	{
		Strip.Mesh->SetVisibility(false);
		return;
	}
	float Distance = 0.0f;
	FVector Side = Strip.LeadingSide;
	const FVector Origin = Strip.Mesh->GetComponentLocation();
	for (int32 Index = 0; Index < Strip.RenderPoints.Num(); ++Index)
	{
		const FTerWeaponScarPoint& Point = Strip.RenderPoints[Index];
		const FVector Previous = Strip.RenderPoints[FMath::Max(Index - 1, 0)].Position;
		const FVector Next = Strip.RenderPoints[FMath::Min(Index + 1, Strip.RenderPoints.Num() - 1)].Position;
		const FVector Tangent = FVector::VectorPlaneProject(Next - Previous, Point.Normal).GetSafeNormal();
		FVector NewSide = FVector::CrossProduct(Point.Normal, Tangent).GetSafeNormal();
		if (!Side.IsNearlyZero() && FVector::DotProduct(NewSide, Side) < 0.0f)
		{
			NewSide = -NewSide;
		}
		Side = Side.IsNearlyZero() ? NewSide : (Side + NewSide).GetSafeNormal();
		if (Index > 0)
		{
			Distance += FVector::Distance(Previous, Point.Position);
		}
		const float TaperLength = FMath::Max(Width * 2.0f, 0.1f);
		const float StartWidth = Strip.bTaperStart ? FMath::Clamp(Distance / TaperLength, 0.0f, 1.0f) : 1.0f;
		const float EndWidth = Strip.bTaperEnd ? FMath::Clamp((TotalLength - Distance) / TaperLength, 0.0f, 1.0f) : 1.0f;
		const float RenderWidth = FMath::Max(Width, 0.1f) * 0.5f * FMath::Min(StartWidth, EndWidth);
		const FVector Offset = Side * RenderWidth;
		const int32 Vertex = Index * 2;
		if (Index >= FMath::Max(0, FirstSegment * 3 - 1) || !FMath::IsNearlyEqual(RenderWidth, Strip.RenderWidths[Index]))
		{
			Strip.Vertices[Vertex] = ProjectEdge(Surface, Point.Position - Offset, Point.Normal) - Origin;
			Strip.Vertices[Vertex + 1] = ProjectEdge(Surface, Point.Position + Offset, Point.Normal) - Origin;
		}
		Strip.RenderWidths[Index] = RenderWidth;
		Strip.Normals[Vertex] = Strip.Normals[Vertex + 1] = Point.Normal;
		const float U = Distance / FMath::Max(Width * 4.0f, 1.0f);
		Strip.UVs[Vertex] = FVector2D(U, 0.0f);
		Strip.UVs[Vertex + 1] = FVector2D(U, 1.0f);
		Strip.BirthTimes[Vertex] = Strip.BirthTimes[Vertex + 1] = FVector2D(Point.Time - Strip.StartTime, 0.0f);
	}
	const int32 LastVertex = Strip.RenderPoints.Num() * 2 - 1;
	Strip.TrailingSide = Side;
	for (int32 Index = LastVertex + 1; Index < Strip.Vertices.Num(); ++Index)
	{
		Strip.Vertices[Index] = Strip.Vertices[LastVertex];
		Strip.Normals[Index] = Strip.Normals[LastVertex];
		Strip.UVs[Index] = Strip.UVs[LastVertex];
		Strip.BirthTimes[Index] = Strip.BirthTimes[LastVertex];
	}
	Strip.Mesh->UpdateMeshSection_LinearColor(0, Strip.Vertices, Strip.Normals, Strip.UVs,
		Strip.BirthTimes, {}, {}, {}, {}, false);
	Strip.Mesh->SetVisibility(true);
}

void UTerWeaponScarComponent::FlushMeshes()
{
	for (FTerWeaponScarStrip& Strip : Strips)
	{
		if (Strip.bDirty && Strip.bActive)
		{
			RebuildStrip(Strip);
		}
		Strip.bDirty = false;
	}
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
			Strip.Mesh->SetVisibility(false);
			if (CurrentStrip == Index)
			{
				FinishContact();
			}
		}
		else
		{
			Strip.Material->SetScalarParameterValue(TEXT("ElapsedTime"), Now - Strip.StartTime);
			bAnyActive = true;
		}
	}
	FlushMeshes();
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
		Strip.Mesh->DestroyComponent();
	}
	Strips.Reset();
	Super::EndPlay(EndPlayReason);
}
