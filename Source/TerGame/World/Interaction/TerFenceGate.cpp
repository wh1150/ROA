#include "World/Interaction/TerFenceGate.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"
#include "World/Progress/TerWorldProgressComponent.h"

ATerFenceGate::ATerFenceGate()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	WorldProgress = CreateDefaultSubobject<UTerWorldProgressComponent>(TEXT("WorldProgress"));
	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	SetRootComponent(Spline);
	Spline->SetMobility(EComponentMobility::Movable);
	Spline->SetCanEverAffectNavigation(false);
	Spline->bInputSplinePointsToConstructionScript = true;
	Spline->SetSplinePoints({FVector::ZeroVector, FVector(250.0, 0.0, 0.0),
		FVector(500.0, 0.0, 0.0), FVector(750.0, 0.0, 0.0)}, ESplineCoordinateSpace::Local);

	GatePivot = CreateDefaultSubobject<USceneComponent>(TEXT("GatePivot"));
	GatePivot->SetupAttachment(Spline);
	GateMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GateMesh"));
	GateMesh->SetupAttachment(GatePivot);
	GateMesh->SetMobility(EComponentMobility::Movable);
	GateMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GateMesh->SetCanEverAffectNavigation(false);
	GateMesh->SetGenerateOverlapEvents(false);

	GateCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("GateCollision"));
	GateCollision->SetupAttachment(GateMesh);
	GateCollision->SetMobility(EComponentMobility::Movable);
	GateCollision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	GateCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GateCollision->SetGenerateOverlapEvents(false);

#if WITH_EDITORONLY_DATA
	OpenDirectionArrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("OpenDirectionArrow"));
	if (OpenDirectionArrow)
	{
		OpenDirectionArrow->SetupAttachment(Spline);
		OpenDirectionArrow->SetMobility(EComponentMobility::Movable);
		OpenDirectionArrow->ArrowColor = FColor(255, 200, 0);
		OpenDirectionArrow->ArrowSize = 1.5f;
	}
#endif

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Panel(
		TEXT("/Game/MapAssets/MilitaryBarriers/Meshes/SM_MilitaryBase_WiredFence_b.SM_MilitaryBase_WiredFence_b"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> EndCap(
		TEXT("/Game/MapAssets/MilitaryBarriers/Meshes/SM_MilitaryBase_WiredFence_EndCap_b.SM_MilitaryBase_WiredFence_EndCap_b"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Gate(
		TEXT("/Game/MapAssets/MilitaryBarriers/Meshes/SM_MilitaryBase_WiredFence_Gate_R.SM_MilitaryBase_WiredFence_Gate_R"));
	PanelMesh = Panel.Object;
	EndCapMesh = EndCap.Object;
	GateStaticMesh = Gate.Object;
	GateMesh->SetStaticMesh(GateStaticMesh);
}

void ATerFenceGate::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	for (UStaticMeshComponent* Panel : FencePanels)
	{
		if (IsValid(Panel)) Panel->DestroyComponent();
	}
	FencePanels.Reset();
	bHasGateSpan = false;
	GateMesh->SetStaticMesh(GateStaticMesh);
	GateMesh->SetVisibility(false);
#if WITH_EDITORONLY_DATA
	if (OpenDirectionArrow) OpenDirectionArrow->SetVisibility(false);
#endif
	GateCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (!PanelMesh || Spline->GetNumberOfSplinePoints() < 2) return;
	const double PanelWidth = PanelMesh->GetBoundingBox().GetSize().X;
	if (PanelWidth <= UE_SMALL_NUMBER) return;

	// Each spline point is a ground joint and each span holds one panel bent between its two points.
	// Spans still longer than 1.5 panels (mid-drag, before respacing) are previewed as evenly split panels.
	const int32 PointCount = Spline->GetNumberOfSplinePoints();
	const bool bLoop = Spline->IsClosedLoop();
	const int32 SpanCount = bLoop ? PointCount : PointCount - 1;
	for (int32 SpanIndex = 0; SpanIndex < SpanCount; ++SpanIndex)
	{
		const FVector Start = Spline->GetLocationAtSplinePoint(SpanIndex, ESplineCoordinateSpace::Local);
		const FVector End = Spline->GetLocationAtSplinePoint((SpanIndex + 1) % PointCount, ESplineCoordinateSpace::Local);
		const FVector Span = End - Start;
		const double Length = Span.Size2D();
		if (Length <= UE_SMALL_NUMBER) continue;

		UStaticMesh* GateLeaf = GateMesh->GetStaticMesh();
		if (SpanIndex == GateSegmentIndex && GateLeaf)
		{
			const FBox Bounds = GateLeaf->GetBoundingBox();
			if (Bounds.GetSize().X <= UE_SMALL_NUMBER) continue;
			const FVector Scale(Length / Bounds.GetSize().X, 1.0, 1.0);
			// The leaf stays upright so it swings level, and extends from the hinge along -X.
			const FVector Facing = bHingeAtSpanStart ? -Span : Span;
			ClosedGateRotation = FRotator(0.0, Facing.Rotation().Yaw, 0.0).Quaternion();
			GatePivot->SetRelativeLocation(bHingeAtSpanStart ? Start : End);
			GateMesh->SetRelativeLocation(-FVector(Bounds.Max.X, Bounds.GetCenter().Y, Bounds.Min.Z) * Scale);
			GateMesh->SetRelativeScale3D(Scale);
			GateMesh->SetVisibility(true);
			GateCollision->SetRelativeLocation(Bounds.GetCenter());
			GateCollision->SetBoxExtent(Bounds.GetExtent());
			GateCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			bHasGateSpan = true;
#if WITH_EDITORONLY_DATA
			if (OpenDirectionArrow)
			{
				// Positive OpenAngle swings the leaf toward -Y of the closed rotation.
				const FQuat Side = FRotator(0.0, OpenAngle >= 0.0f ? -90.0 : 90.0, 0.0).Quaternion();
				OpenDirectionArrow->SetRelativeLocationAndRotation(
					(Start + End) * 0.5 + FVector(0.0, 0.0, Bounds.GetSize().Z * 0.5), ClosedGateRotation * Side);
				OpenDirectionArrow->SetVisibility(true);
			}
#endif
			continue;
		}

		const int32 Pieces = Length > PanelWidth * 1.5 ? FMath::RoundToInt(Length / PanelWidth) : 1;
		for (int32 Piece = 0; Piece < Pieces; ++Piece)
		{
			const bool bLastPiece = Piece == Pieces - 1;
			const bool bCapped = bLastPiece && (SpanIndex == GateSegmentIndex - 1 || (!bLoop && SpanIndex == SpanCount - 1));
			UStaticMesh* Mesh = bCapped && EndCapMesh ? EndCapMesh.Get() : PanelMesh.Get();
			const FBox Bounds = Mesh->GetBoundingBox();
			if (Bounds.GetSize().X <= UE_SMALL_NUMBER) continue;

			const FVector A = FMath::Lerp(Start, End, double(Piece) / Pieces);
			const FVector B = FMath::Lerp(Start, End, double(Piece + 1) / Pieces);
			// Run the spline mesh level so its cross-sections (posts) stay vertical, and carry each joint's
			// height in the start/end offsets: the mesh shears linearly from A's height to B's.
			const FVector FlatA(A.X, A.Y, 0.0);
			const FVector FlatB(B.X, B.Y, 0.0);
			const FVector FlatTangent = FlatB - FlatA;
			USplineMeshComponent* Panel = NewObject<USplineMeshComponent>(this, NAME_None, RF_Transactional);
			Panel->CreationMethod = EComponentCreationMethod::UserConstructionScript;
			Panel->SetupAttachment(Spline);
			Panel->SetMobility(EComponentMobility::Movable);
			// The mesh's simple collision is bent and sheared with the panel (boxes become convex hulls).
			Panel->SetCollisionProfileName(TEXT("BlockAllDynamic"));
			Panel->SetGenerateOverlapEvents(false);
			Panel->SetStaticMesh(Mesh);
			Panel->SetForwardAxis(ESplineMeshAxis::X, false);
			Panel->SetSplineUpDir(FVector::UpVector, false);
			Panel->SetStartOffset(FVector2D(-Bounds.GetCenter().Y, A.Z - Bounds.Min.Z), false);
			Panel->SetEndOffset(FVector2D(-Bounds.GetCenter().Y, B.Z - Bounds.Min.Z), false);
			Panel->SetStartAndEnd(FlatA, FlatTangent, FlatB, FlatTangent, false);
			Panel->RegisterComponent();
			FencePanels.Add(Panel);
		}
	}
	ApplyGateRotation();
}

FVector ATerFenceGate::SnapToGround(const FVector& LocalPoint) const
{
	if (!bSnapToGround || !GetWorld()) return LocalPoint;
	const FTransform SplineTransform = Spline->GetComponentTransform();
	const FVector World = SplineTransform.TransformPosition(LocalPoint);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(TerFenceGateGroundSnap), false, this);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByObjectType(Hit, World + FVector(0.0, 0.0, GroundTraceUp),
		World - FVector(0.0, 0.0, GroundTraceDown), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		return SplineTransform.InverseTransformPosition(Hit.ImpactPoint);
	}
	return LocalPoint;
}

void ATerFenceGate::RespacePoints()
{
	if (!PanelMesh || Spline->GetNumberOfSplinePoints() < 2) return;
	const double PanelWidth = PanelMesh->GetBoundingBox().GetSize().X;
	if (PanelWidth <= UE_SMALL_NUMBER) return;
	UStaticMesh* GateLeaf = GateMesh->GetStaticMesh();
	const double GateWidth = GateLeaf ? GateLeaf->GetBoundingBox().GetSize().X : 0.0;
	const int32 PointCount = Spline->GetNumberOfSplinePoints();
	const bool bLoop = Spline->IsClosedLoop();
	const int32 SpanCount = bLoop ? PointCount : PointCount - 1;
	const bool bHasGate = GateSegmentIndex < SpanCount && GateWidth > UE_SMALL_NUMBER;
	// The gate span is re-created where the old gate span started.
	const double GateDistance = bHasGate ? Spline->GetDistanceAlongSplineAtSplinePoint(GateSegmentIndex) : 0.0;

	const double TotalLength = Spline->GetSplineLength();
	const auto PointAt = [this, TotalLength](const double Distance)
	{
		return Spline->GetLocationAtDistanceAlongSpline(FMath::Min(Distance, TotalLength), ESplineCoordinateSpace::Local);
	};
	// Spacing is horizontal, so ground snapping changes only heights and a second pass reproduces the same points.
	TArray<FVector> Joints = {PointAt(0.0)};
	int32 NewGateIndex = INDEX_NONE;
	double Distance = 0.0;
	constexpr int32 MaxSpans = 512;
	while (Distance < TotalLength - 1.0 && Joints.Num() <= MaxSpans)
	{
		const bool bGateSpan = bHasGate && NewGateIndex == INDEX_NONE && Distance >= GateDistance - PanelWidth * 0.5;
		const double Width = bGateSpan ? GateWidth : PanelWidth;
		const FVector From = Joints.Last();
		// A chord is never longer than its arc, so the target lies at or beyond Distance + Width.
		double Low = Distance;
		double High = Distance + Width;
		while (High < TotalLength && FVector::Dist2D(PointAt(High), From) < Width)
		{
			Low = High;
			High += Width * 0.5;
		}
		if (High >= TotalLength && FVector::Dist2D(PointAt(TotalLength), From) < Width)
		{
			// The remainder becomes one short span (or the loop's closing span).
			if (!bLoop && FVector::Dist2D(PointAt(TotalLength), From) > 1.0) Joints.Add(PointAt(TotalLength));
			break;
		}
		for (int32 Step = 0; Step < 20; ++Step)
		{
			const double Mid = (Low + High) * 0.5;
			if (FVector::Dist2D(PointAt(Mid), From) < Width) Low = Mid;
			else High = Mid;
		}
		if (bGateSpan) NewGateIndex = Joints.Num() - 1;
		Distance = High;
		Joints.Add(PointAt(Distance));
	}
	if (bLoop && Joints.Num() > 1 && FVector::Dist2D(Joints.Last(), Joints[0]) <= 1.0) Joints.Pop();
	if (Joints.Num() < 2) return;
	for (FVector& Joint : Joints)
	{
		Joint = SnapToGround(Joint);
	}

	Modify();
	Spline->Modify();
	Spline->SetSplinePoints(Joints, ESplineCoordinateSpace::Local, false);
	for (int32 Index = 0; Index < Joints.Num(); ++Index)
	{
		Spline->SetSplinePointType(Index, ESplinePointType::Linear, false);
	}
	Spline->UpdateSpline();
	Spline->bSplineHasBeenEdited = true;
	if (NewGateIndex != INDEX_NONE) GateSegmentIndex = NewGateIndex;
}

void ATerFenceGate::ResamplePoints()
{
	RespacePoints();
#if WITH_EDITOR
	RerunConstructionScripts();
#endif
}

#if WITH_EDITOR
void ATerFenceGate::PostEditMove(const bool bFinished)
{
	// Runs once when a point drag (or actor move) is released; the base call then rebuilds the panels.
	if (bFinished && bAutoRespace) RespacePoints();
	Super::PostEditMove(bFinished);
}
#endif

void ATerFenceGate::BeginPlay()
{
	Super::BeginPlay();
	WorldProgress->OnProgressResolved.AddUniqueDynamic(this, &ThisClass::HandleProgressResolved);
	if (WorldProgress->IsProgressReady())
	{
		HandleProgressResolved(WorldProgress->IsCompleted());
	}
}

void ATerFenceGate::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	WorldProgress->OnProgressResolved.RemoveDynamic(this, &ThisClass::HandleProgressResolved);
	Super::EndPlay(EndPlayReason);
}

void ATerFenceGate::HandleProgressResolved(const bool bCompleted)
{
	bOpened = bCompleted;
	OpenAlpha = bCompleted ? 1.0f : 0.0f;
	OpenTimeAlpha = OpenAlpha;
	ApplyGateRotation();
	SetActorTickEnabled(false);
}

void ATerFenceGate::Open()
{
	if (!WorldProgress->IsProgressReady() || bOpened || !bHasGateSpan) return;
	WorldProgress->RecordCompleted();
	SetActorTickEnabled(true);
}

void ATerFenceGate::SetEventActive_Implementation(const bool bActive, const bool bImmediate)
{
	if (!bActive) return;
	if (bImmediate) OpenTimeAlpha = 1.0f;
	Open();
}

bool ATerFenceGate::IsEventActive_Implementation() const
{
	return bOpened;
}

void ATerFenceGate::ApplyGateRotation()
{
	const FQuat Swing(FVector::UpVector, FMath::DegreesToRadians(OpenAngle * OpenAlpha));
	GatePivot->SetRelativeRotation(Swing * ClosedGateRotation);
}

void ATerFenceGate::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	OpenTimeAlpha = FMath::Min(1.0f, OpenTimeAlpha + DeltaSeconds / FMath::Max(0.01f, OpenDuration));
	OpenAlpha = OpenCurve
		? FMath::Clamp(OpenCurve->GetFloatValue(OpenTimeAlpha), 0.0f, 1.0f)
		: FMath::SmoothStep(0.0f, 1.0f, OpenTimeAlpha);
	if (OpenTimeAlpha >= 1.0f) OpenAlpha = 1.0f;
	ApplyGateRotation();
	if (OpenTimeAlpha >= 1.0f)
	{
		bOpened = true;
		SetActorTickEnabled(false);
	}
}
