#include "Suget/Scan/TerScanPathActor.h"

#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"

namespace TerScanPathMaterial
{
	static const FName ScanOrigin{TEXT("ScanOrigin")};
	// --- X: 스캔 시작 게임 시각, Y: 파동 속도(cm/s), Z: 표시 반경(cm), W: 표시 시간(s). W가 0이면 미리보기로 항상 표시.
	static const FName ScanPathReveal{TEXT("ScanPathReveal")};
	// --- X: 점멸 횟수, Y: 점멸 기간, Z: 점멸 시작 시각(스캔 시작 기준).
	static const FName ScanExitBlink{TEXT("ScanExitBlink")};
}

ATerScanPathActor::ATerScanPathActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetCanBeDamaged(false);
	SetHidden(true);

	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	Spline->SetMobility(EComponentMobility::Static);
	RootComponent = Spline;
}

void ATerScanPathActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	const float Length = Spline->GetSplineLength();
	if (!PathMesh || Length <= UE_KINDA_SMALL_NUMBER)
	{
		return;
	}

	const int32 SegmentCount = FMath::Max(1, FMath::RoundToInt(Length / SegmentLength));
	const float Step = Length / SegmentCount;
	const float MeshWidth = FMath::Max(PathMesh->GetBounds().BoxExtent.Y * 2.0, 1.0);
	const FVector2D Scale(PathWidth / MeshWidth, 1.0f);

	for (int32 Index = 0; Index < SegmentCount; ++Index)
	{
		const float StartDistance = Step * Index;
		const float EndDistance = Step * (Index + 1);
		const FVector StartUp = Spline->GetUpVectorAtDistanceAlongSpline(StartDistance, ESplineCoordinateSpace::Local);
		const FVector EndUp = Spline->GetUpVectorAtDistanceAlongSpline(EndDistance, ESplineCoordinateSpace::Local);

		USplineMeshComponent* Segment = NewObject<USplineMeshComponent>(this, NAME_None, RF_Transactional);
		Segment->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		Segment->SetMobility(EComponentMobility::Static);
		Segment->SetupAttachment(Spline);
		Segment->SetStaticMesh(PathMesh);
		Segment->SetMaterial(0, PathMaterial);
		Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Segment->SetGenerateOverlapEvents(false);
		Segment->SetCanEverAffectNavigation(false);
		Segment->SetCastShadow(false);
		Segment->SetSplineUpDir(StartUp, false);
		Segment->SetStartScale(Scale, false);
		Segment->SetEndScale(Scale, false);
		Segment->SetStartAndEnd(
			Spline->GetLocationAtDistanceAlongSpline(StartDistance, ESplineCoordinateSpace::Local) + StartUp * SurfaceOffset,
			Spline->GetDirectionAtDistanceAlongSpline(StartDistance, ESplineCoordinateSpace::Local) * Step,
			Spline->GetLocationAtDistanceAlongSpline(EndDistance, ESplineCoordinateSpace::Local) + EndUp * SurfaceOffset,
			Spline->GetDirectionAtDistanceAlongSpline(EndDistance, ESplineCoordinateSpace::Local) * Step,
			false);
		Segment->RegisterComponent();
	}
}

void ATerScanPathActor::BeginScanReveal(const FVector& ScanOrigin, float ScanRadius, float WaveSpeed)
{
	UWorld* World = GetWorld();
	if (!World || !PathMaterial || ScanRadius <= 0.0f ||
		!FMath::SphereAABBIntersection(ScanOrigin, FMath::Square(static_cast<double>(ScanRadius)), Spline->Bounds.GetBox().ExpandBy(PathWidth)))
	{
		return;
	}

	if (!PathMaterialInstance)
	{
		PathMaterialInstance = UMaterialInstanceDynamic::Create(PathMaterial, this);
		TInlineComponentArray<USplineMeshComponent*> Segments(this);
		for (USplineMeshComponent* Segment : Segments)
		{
			Segment->SetMaterial(0, PathMaterialInstance);
		}
	}

	// --- 고정값만 스캔마다 한 번 넘기고, 등장·범위·점멸은 셰이더가 게임 시간으로 계산한다.
	const float BlinkDuration = FMath::Min(ExitBlinkDuration, DisplayDuration);
	PathMaterialInstance->SetVectorParameterValue(TerScanPathMaterial::ScanOrigin, FLinearColor(ScanOrigin));
	PathMaterialInstance->SetVectorParameterValue(TerScanPathMaterial::ScanPathReveal,
		FLinearColor(static_cast<float>(World->GetTimeSeconds()), FMath::Max(WaveSpeed, 1.0f), ScanRadius, DisplayDuration));
	PathMaterialInstance->SetVectorParameterValue(TerScanPathMaterial::ScanExitBlink,
		FLinearColor(FMath::Max(1, ExitBlinkCount), BlinkDuration, DisplayDuration - BlinkDuration, 0.0f));

	SetActorHiddenInGame(false);
	World->GetTimerManager().SetTimer(HideTimer, this, &ATerScanPathActor::HidePath, DisplayDuration, false);
}

void ATerScanPathActor::HidePath()
{
	SetActorHiddenInGame(true);
}

void ATerScanPathActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HideTimer);
	}
	Super::EndPlay(EndPlayReason);
}
