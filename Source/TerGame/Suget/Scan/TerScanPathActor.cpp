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
	// --- X: 스캔 시작 게임 시각, Y: 파동 속도(cm/s), Z: 표시 반경(cm), W: 등장 시간(s). W가 0이면 미리보기로 항상 표시.
	static const FName ScanPathReveal{TEXT("ScanPathReveal")};
	// --- X: 퇴장 파동 출발 시각(스캔 시작 기준), Y: 퇴장 시간(s).
	static const FName ScanPathExit{TEXT("ScanPathExit")};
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
	BuildSegments();
}

void ATerScanPathActor::BeginPlay()
{
	Super::BeginPlay();
	// --- 쿠킹된 맵은 생성 단계를 다시 실행하지 않는다. 저장된 구간이 없으면 여기서 만든다.
	TInlineComponentArray<USplineMeshComponent*> Segments(this);
	if (Segments.IsEmpty())
	{
		BuildSegments();
	}
}

void ATerScanPathActor::BuildSegments()
{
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

	const bool bCreateMaterial = !PathMaterialInstance;
	if (bCreateMaterial)
	{
		PathMaterialInstance = UMaterialInstanceDynamic::Create(PathMaterial, this);
	}

	// --- 긴 길에서도 표시 반경에 걸친 구간만 그린다. 반경 밖 구간은 다음 스캔까지 꺼 둔다.
	const double RadiusSquared = FMath::Square(static_cast<double>(ScanRadius));
	TInlineComponentArray<USplineMeshComponent*> Segments(this);
	for (USplineMeshComponent* Segment : Segments)
	{
		if (bCreateMaterial)
		{
			Segment->SetMaterial(0, PathMaterialInstance);
		}
		Segment->SetVisibility(FMath::SphereAABBIntersection(ScanOrigin, RadiusSquared, Segment->Bounds.GetBox()));
	}

	// --- 고정값만 스캔마다 한 번 넘기고, 등장·퇴장 파동과 커브 재생은 셰이더가 게임 시간으로 계산한다.
	const float Speed = FMath::Max(WaveSpeed, 1.0f);
	const float Appear = FMath::Max(AppearDuration, 0.01f);
	const float Exit = FMath::Max(ExitDuration, 0.01f);
	PathMaterialInstance->SetVectorParameterValue(TerScanPathMaterial::ScanOrigin, FLinearColor(ScanOrigin));
	PathMaterialInstance->SetVectorParameterValue(TerScanPathMaterial::ScanPathReveal,
		FLinearColor(static_cast<float>(World->GetTimeSeconds()), Speed, ScanRadius, Appear));
	PathMaterialInstance->SetVectorParameterValue(TerScanPathMaterial::ScanPathExit,
		FLinearColor(ExitStartTime, Exit, 0.0f, 0.0f));

	// --- 퇴장 파동이 표시 반경 끝까지 가서 마지막 지점이 사라진 뒤 숨긴다.
	SetActorHiddenInGame(false);
	World->GetTimerManager().SetTimer(HideTimer, this, &ATerScanPathActor::HidePath,
		ExitStartTime + ScanRadius / Speed + Exit, false);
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
