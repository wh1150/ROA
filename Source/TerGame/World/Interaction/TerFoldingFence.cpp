#include "World/Interaction/TerFoldingFence.h"

#include "Components/BoxComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

ATerFoldingFence::ATerFoldingFence()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	SetRootComponent(Spline);
	Spline->SetMobility(EComponentMobility::Movable);
	Spline->SetCanEverAffectNavigation(false);
	Spline->bInputSplinePointsToConstructionScript = true;
	Spline->SetLocationAtSplinePoint(1, FVector(1000.0, 0.0, 0.0), ESplineCoordinateSpace::Local);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Panel(
		TEXT("/Game/MapAssets/MilitaryBarriers/Meshes/SM_MilitaryBase_WiredFence_b.SM_MilitaryBase_WiredFence_b"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> EndCap(
		TEXT("/Game/MapAssets/MilitaryBarriers/Meshes/SM_MilitaryBase_WiredFence_EndCap_b.SM_MilitaryBase_WiredFence_EndCap_b"));
	PanelMesh = Panel.Object;
	EndCapMesh = EndCap.Object;
}

void ATerFoldingFence::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	for (const FTerFoldingFencePanel& Panel : Panels)
	{
		if (IsValid(Panel.Collision)) Panel.Collision->DestroyComponent();
		if (IsValid(Panel.Mesh)) Panel.Mesh->DestroyComponent();
	}
	Panels.Reset();
	if (!PanelMesh || Spline->GetNumberOfSplinePoints() < 2) return;

	const double PanelWidth = PanelMesh->GetBoundingBox().GetSize().X;
	if (PanelWidth <= UE_SMALL_NUMBER) return;

	const int32 PointCount = Spline->GetNumberOfSplinePoints();
	for (int32 Index = 0; Index < PointCount; ++Index)
	{
		Spline->SetSplinePointType(Index, ESplinePointType::Linear, false);
	}
	Spline->SetClosedLoop(false, false);
	Spline->UpdateSpline();

	TArray<FVector> Joints;
	AnchorLocation = Spline->GetLocationAtSplinePoint(0, ESplineCoordinateSpace::Local);
	Joints.Add(AnchorLocation);
	for (int32 Index = 0; Index < PointCount - 1; ++Index)
	{
		const FVector Start = Spline->GetLocationAtSplinePoint(Index, ESplineCoordinateSpace::Local);
		const FVector End = Spline->GetLocationAtSplinePoint(Index + 1, ESplineCoordinateSpace::Local);
		const double Length = FVector::Distance(Start, End);
		if (Length <= UE_SMALL_NUMBER) continue;
		const int32 Count = FMath::Max(1, FMath::RoundToInt(Length / PanelWidth));
		for (int32 Piece = 1; Piece <= Count; ++Piece)
		{
			Joints.Add(FMath::Lerp(Start, End, double(Piece) / Count));
		}
	}

	Panels.Reserve(Joints.Num() - 1);
	for (int32 Index = 0; Index < Joints.Num() - 1; ++Index)
	{
		UStaticMesh* Mesh = Index == Joints.Num() - 2 && EndCapMesh ? EndCapMesh.Get() : PanelMesh.Get();
		const FBox Bounds = Mesh->GetBoundingBox();
		if (Bounds.GetSize().X <= UE_SMALL_NUMBER) continue;
		const FVector Span = Joints[Index + 1] - Joints[Index];
		FTerFoldingFencePanel& Panel = Panels.AddDefaulted_GetRef();
		Panel.Length = Span.Size();
		Panel.ClosedRotation = Span.ToOrientationQuat();
		const FVector Scale(Panel.Length / Bounds.GetSize().X, 1.0, 1.0);
		Panel.MeshOffset = -FVector(Bounds.Min.X, Bounds.GetCenter().Y, Bounds.Min.Z) * Scale;
		Panel.Mesh = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transactional);
		Panel.Mesh->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		Panel.Mesh->SetupAttachment(Spline);
		Panel.Mesh->SetMobility(EComponentMobility::Movable);
		Panel.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Panel.Mesh->SetCanEverAffectNavigation(false);
		Panel.Mesh->SetGenerateOverlapEvents(false);
		Panel.Mesh->SetStaticMesh(Mesh);
		Panel.Mesh->SetRelativeScale3D(Scale);
		Panel.Mesh->RegisterComponent();

		Panel.Collision = NewObject<UBoxComponent>(this, NAME_None, RF_Transactional);
		Panel.Collision->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		Panel.Collision->SetupAttachment(Panel.Mesh);
		Panel.Collision->SetMobility(EComponentMobility::Movable);
		Panel.Collision->SetRelativeLocation(Bounds.GetCenter());
		Panel.Collision->SetBoxExtent(Bounds.GetExtent());
		Panel.Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Panel.Collision->SetGenerateOverlapEvents(false);
		Panel.Collision->RegisterComponent();
	}
	ApplyFold();
}

void ATerFoldingFence::Open()
{
	if (bOpened || Panels.IsEmpty()) return;
	SetActorTickEnabled(true);
}

void ATerFoldingFence::SetEventActive_Implementation(const bool bActive, const bool bImmediate)
{
	if (!bActive) return;
	if (bImmediate) OpenTimeAlpha = 1.0f;
	Open();
}

bool ATerFoldingFence::IsEventActive_Implementation() const
{
	return bOpened;
}

void ATerFoldingFence::ApplyFold()
{
	if (Panels.IsEmpty()) return;
	FVector Joint = AnchorLocation;
	const float BaseYaw = Panels[0].ClosedRotation.Rotator().Yaw;
	for (int32 Index = 0; Index < Panels.Num(); ++Index)
	{
		const FTerFoldingFencePanel& Panel = Panels[Index];
		const float Angle = FMath::Clamp(FoldAngle, -89.0f, 89.0f) * (Index % 2 == 0 ? 1.0f : -1.0f);
		const FQuat FoldedRotation = FRotator(0.0, BaseYaw + Angle, 0.0).Quaternion();
		const FQuat Rotation = FQuat::Slerp(Panel.ClosedRotation, FoldedRotation, OpenAlpha).GetNormalized();
		Panel.Mesh->SetRelativeLocationAndRotation(Joint + Rotation.RotateVector(Panel.MeshOffset), Rotation);
		Joint += Rotation.RotateVector(FVector(Panel.Length, 0.0, 0.0));
	}
}

void ATerFoldingFence::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	OpenTimeAlpha = FMath::Min(1.0f, OpenTimeAlpha + DeltaSeconds / FMath::Max(0.01f, OpenDuration));
	OpenAlpha = OpenCurve
		? FMath::Clamp(OpenCurve->GetFloatValue(OpenTimeAlpha), 0.0f, 1.0f)
		: FMath::SmoothStep(0.0f, 1.0f, OpenTimeAlpha);
	if (OpenTimeAlpha >= 1.0f) OpenAlpha = 1.0f;
	ApplyFold();
	if (OpenTimeAlpha >= 1.0f)
	{
		bOpened = true;
		SetActorTickEnabled(false);
	}
}
