#include "Suget/Scan/TerScanComponent.h"

#include "Suget/Scan/TerScannableComponent.h"
#include "Suget/Scan/TerScanPathActor.h"
#include "UI/Scan/TerScanMarkerWidget.h"
#include "EngineUtils.h"
#include "Suget/TerSuget.h"
#include "Suget/TerSugetFaceComponent.h"
#include "CollisionQueryParams.h"
#include "Camera/CameraComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Physics/TerPhysics.h"
#include "Rendering/TerCustomStencil.h"

struct UTerScanComponent::FMaterialParameters
{
	inline static const FName ScanClock{TEXT("ScanClock")};
	inline static const FName ScanArrival{TEXT("ScanArrival")};
	inline static const FName ScanDisplayDuration{TEXT("ScanDisplayDuration")};
	inline static const FName ScanDisplayActive{TEXT("ScanDisplayActive")};
	inline static const FName AmbientDisplayRise{TEXT("AmbientDisplayRise")};
	inline static const FName ScanExitBlink{TEXT("ScanExitBlink")};
	inline static const FName StampOrigin{TEXT("StampOrigin")};
	inline static const FName ScanOrigin{TEXT("ScanOrigin")};
	inline static const FName ScanDuration{TEXT("ScanDuration")};
	inline static const FName ScanVisualRadius{TEXT("ScanVisualRadius")};
	inline static const FName ScanVisualFadeStartRadius{TEXT("ScanVisualFadeStartRadius")};
	inline static const FName ScanAfterglow{TEXT("ScanAfterglow")};
	inline static const FName SolidBand{TEXT("SolidBand")};
	inline static const FName AmbientMode{TEXT("AmbientMode")};
	inline static const FName AmbientSeed{TEXT("AmbientSeed")};
	inline static const FName AmbientColor{TEXT("AmbientColor")};
	inline static const FName PlayerOrigin{TEXT("PlayerOrigin")};
	inline static const FName ScanDisplayMode{TEXT("ScanDisplayMode")};
};

UTerScanComponent::UTerScanComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;

	// BP_Suget's tuned growth: expand past the resting radius, then settle.
	FRichCurveKey StartKey(0.0f, 0.4f, -0.002005f, -0.002003f, RCIM_Cubic);
	FRichCurveKey PeakKey(0.157012f, 1.191786f, 1.705235f, 1.705235f, RCIM_Cubic);
	FRichCurveKey EndKey(0.3f, 1.0f, -0.058814f, -0.019047f, RCIM_Cubic);
	StartKey.TangentMode = RCTM_User;
	PeakKey.TangentMode = RCTM_User;
	EndKey.TangentMode = RCTM_User;
	ScanOrbitGrowCurve.GetRichCurve()->SetKeys({StartKey, PeakKey, EndKey});

	// BP_Suget's one-second display rise, retaining its edited tangents.
	FRichCurveKey DisplayStartKey(0.025f, 0.0f, 2.575340f, 2.575329f, RCIM_Cubic);
	FRichCurveKey DisplayEndKey(1.0f, 1.0f, 0.0f, 0.0f, RCIM_Cubic);
	DisplayStartKey.TangentMode = RCTM_User;
	DisplayEndKey.TangentMode = RCTM_User;
	ScanDisplayRiseCurve.GetRichCurve()->SetKeys({DisplayStartKey, DisplayEndKey});
}

bool UTerScanComponent::PulseScan(APlayerController* RequestingPlayer)
{
	if (bExecutionOrbit) return false;
	AActor* Scanner = GetOwner();
	UWorld* World = GetWorld();
	if (bScanActive || !IsValid(Scanner) || !IsValid(RequestingPlayer) ||
		!RequestingPlayer->IsLocalController() || !World)
	{
		return false;
	}
	if (const ATerSuget* Suget = Cast<ATerSuget>(Scanner); Suget && !Suget->CanScan())
	{
		return false;
	}

	if (VisualizationPawn.IsStale() || VisualizationPawn.Get() != RequestingPlayer->GetPawn())
	{
		ReleaseVisualizationPool();
		VisualizationPawn = RequestingPlayer->GetPawn();
	}
	ScanOrigin = Scanner->GetActorLocation();
	ScanElapsed = 0.0f;
	VisualizationEndTime = FMath::Max(ScanDuration, 0.1f) + FMath::Max(ScanAfterglowDuration, 0.1f);
	MaterialClock = FLinearColor(static_cast<float>(World->GetTimeSeconds()), 0.0f, Scanner->CustomTimeDilation, 1.0f);
	NextResultIndex = 0;
	bTargetsCompleted = false;
	ActiveRequestingPlayer = RequestingPlayer;
	PrepareMarkerWidget(RequestingPlayer);
	PendingResults = GatherScanResults(RequestingPlayer);
	RevealedResults.Reset(PendingResults.Num());
	// --- 길 안내 띠는 표시 파동과 같은 속도로 드러나고, 표시 범위는 대상 탐지 반경을 따른다.
	const float WaveSpeed = FMath::Max(ScanVisualRadius, 1.0f) / FMath::Max(ScanDuration, 0.1f);
	for (TActorIterator<ATerScanPathActor> It(World); It; ++It)
	{
		It->BeginScanReveal(ScanOrigin, ScanRadius, WaveSpeed);
	}
	bScanActive = true;
	CreateWaveVisualization();
	CreateOrbitVisualization();
	CreateAmbientVisualization();
	CreateFaceVisualization();
	SetComponentTickEnabled(true);
	return true;
}

void UTerScanComponent::PrepareMarkerWidget(APlayerController* RequestingPlayer)
{
	if (MarkerWidget && MarkerWidget->GetOwningPlayer() != RequestingPlayer)
	{
		MarkerWidget->ClearMarkers();
		MarkerWidget->RemoveFromParent();
		MarkerWidget = nullptr;
	}
	if (!MarkerWidget && MarkerWidgetClass)
	{
		MarkerWidget = CreateWidget<UTerScanMarkerWidget>(RequestingPlayer, MarkerWidgetClass);
		if (MarkerWidget)
		{
			MarkerWidget->AddToPlayerScreen(20);
		}
	}
	if (MarkerWidget)
	{
		MarkerWidget->ClearMarkers();
	}
}

void UTerScanComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelScan();
	ReleaseVisualizationPool();
	if (MarkerWidget)
	{
		MarkerWidget->ClearMarkers();
		MarkerWidget->RemoveFromParent();
		MarkerWidget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void UTerScanComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bExecutionOrbit)
	{
		ScanElapsed = FMath::Fmod(ScanElapsed + DeltaTime, 1.15f);
		UpdateMaterialClock(DeltaTime);
		UpdateOrbitVisualization();
		return;
	}

	const ATerSuget* Suget = Cast<ATerSuget>(GetOwner());
	if (!bScanActive || !IsValid(ActiveRequestingPlayer) || !ActiveRequestingPlayer->IsLocalController() ||
		(Suget && !Suget->CanScan()))
	{
		CancelScan();
		return;
	}

	if (VisualizationPawn.IsStale() || VisualizationPawn.Get() != ActiveRequestingPlayer->GetPawn())
	{
		CancelScan();
		ReleaseVisualizationPool();
		return;
	}

	ScanElapsed += DeltaTime;
	UpdateMaterialClock(DeltaTime);
	const float Progress = FMath::Clamp(ScanElapsed / FMath::Max(ScanDuration, 0.1f), 0.0f, 1.0f);
	const float CurrentRadius = FMath::Max(ScanVisualRadius, 1.0f) * Progress;
	UpdateOrbitVisualization();
	UpdateWaveVisualization();
	UpdateAmbientVisualization(DeltaTime);
	UpdateFaceVisualization();
	if (!bTargetsCompleted)
	{
		RevealReachedTargets(FMath::Min(CurrentRadius, ScanRadius));
		if (CurrentRadius >= ScanRadius || Progress >= 1.0f)
		{
			FinishScan();
		}
	}

	if (ScanElapsed >= VisualizationEndTime)
	{
		CancelScan();
	}
}

TArray<FTerScanResult> UTerScanComponent::GatherScanResults(APlayerController* RequestingPlayer) const
{
	TArray<FTerScanResult> Results;
	AActor* Scanner = GetOwner();
	UWorld* World = GetWorld();
	if (!IsValid(Scanner) || !IsValid(RequestingPlayer) || !World)
	{
		return Results;
	}

	FCollisionObjectQueryParams ObjectQuery;
	ObjectQuery.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectQuery.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectQuery.AddObjectTypesToQuery(ECC_Pawn);
	ObjectQuery.AddObjectTypesToQuery(TerObjectType::Enemy);
	ObjectQuery.AddObjectTypesToQuery(TerObjectType::Interactable);

	FCollisionQueryParams OverlapParams(SCENE_QUERY_STAT(TerScanPulse), false, Scanner);
	if (APawn* RequestingPawn = RequestingPlayer->GetPawn())
	{
		OverlapParams.AddIgnoredActor(RequestingPawn);
	}

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, ScanOrigin, FQuat::Identity, ObjectQuery,
		FCollisionShape::MakeSphere(ScanRadius), OverlapParams);

	TSet<TObjectPtr<AActor>> ProcessedActors;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Candidate = Overlap.GetActor();
		if (!IsValid(Candidate) || ProcessedActors.Contains(Candidate))
		{
			continue;
		}
		ProcessedActors.Add(Candidate);

		UTerScannableComponent* Scannable = Candidate->FindComponentByClass<UTerScannableComponent>();
		if (!Scannable || !Scannable->IsScanEnabled())
		{
			continue;
		}

		const FVector ScanLocation = Scannable->GetScanWorldLocation();
		const float Distance = FVector::Distance(ScanOrigin, ScanLocation);
		const float TargetMaxDistance = Scannable->GetMaxScanDistance();
		if (Distance > (TargetMaxDistance > 0.0f ? FMath::Min(ScanRadius, TargetMaxDistance) : ScanRadius))
		{
			continue;
		}
		FTerScanResult& Result = Results.AddDefaulted_GetRef();
		Result.TargetActor = Candidate;
		Result.ScannableComponent = Scannable;
		Result.Info = Scannable->GetScannableInfo();
		Result.WorldLocation = ScanLocation;
		Result.Distance = Distance;
	}

	Results.Sort([](const FTerScanResult& Left, const FTerScanResult& Right)
	{
		return Left.Distance < Right.Distance;
	});
	return Results;
}

void UTerScanComponent::CollectRenderWarmup(AActor* WarmupOwner,
	TArray<TObjectPtr<UStaticMeshComponent>>& OutComponents,
	TArray<TObjectPtr<UMaterialInterface>>& OutMaterials) const
{
	if (ScanSurfaceMaterial) OutMaterials.AddUnique(ScanSurfaceMaterial);
	if (MarkerWidgetClass)
	{
		if (UMaterialInterface* Outline = GetDefault<UTerScanMarkerWidget>(MarkerWidgetClass)->GetOutlineMaterial())
		{
			OutMaterials.AddUnique(Outline);
		}
	}
	auto AddMesh = [&](UStaticMesh* Mesh, UMaterialInterface* Material, bool bCustomDepth)
	{
		if (!Mesh || !Material)
		{
			return;
		}
		OutMaterials.AddUnique(Material);
		if (OutComponents.ContainsByPredicate([&](const UStaticMeshComponent* Component)
		{
			return Component->GetStaticMesh() == Mesh && Component->GetMaterial(0) == Material
				&& Component->bRenderCustomDepth == bCustomDepth;
		})) return;
		UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(WarmupOwner);
		Component->SetVisibility(false);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCastShadow(false);
		Component->SetStaticMesh(Mesh);
		Component->SetMaterial(0, Material);
		Component->SetRenderCustomDepth(bCustomDepth);
		Component->SetCustomDepthStencilValue(TerCustomStencil::ScanOrbit);
		Component->RegisterComponent();
		OutComponents.Add(Component);
	};
	AddMesh(OrbitBandMesh, ScanOrbitMaterial, true);
	AddMesh(OrbitBandMesh, ScanAmbientMaterial, true);
	AddMesh(HologramPanelMesh, ScanAmbientMaterial, true);
	if (ScanFaceDisplay == ETerScanFaceDisplay::HologramPanel)
	{
		AddMesh(HologramPanelMesh, ScanFacePanelMaterial, false);
	}
}

void UTerScanComponent::CreateWaveVisualization()
{
	AActor* ViewTarget = ActiveRequestingPlayer->GetViewTarget();
	if (!IsValid(ViewTarget) || !ScanSurfaceMaterial)
	{
		return;
	}

	TInlineComponentArray<UCameraComponent*> Cameras(ViewTarget);
	for (UCameraComponent* Camera : Cameras)
	{
		if (Camera->IsActive())
		{
			ActiveScanCamera = Camera;
			break;
		}
	}
	if (!ActiveScanCamera)
	{
		return;
	}

	if (!IsValid(PooledScanMaterial) || PooledScanMaterial->Parent != ScanSurfaceMaterial)
	{
		PooledScanMaterial = UMaterialInstanceDynamic::Create(ScanSurfaceMaterial, this);
	}
	ActiveScanMaterial = PooledScanMaterial;
	ActiveScanMaterial->SetVectorParameterValue(FMaterialParameters::ScanClock, MaterialClock);
	if (APawn* Pawn = ActiveRequestingPlayer->GetPawn())
	{
		// Freeze the cylinder center at launch so stamped lines stay on their original surfaces.
		ActiveScanMaterial->SetVectorParameterValue(FMaterialParameters::StampOrigin, FLinearColor(Pawn->GetActorLocation()));
		TInlineComponentArray<UMeshComponent*> Meshes(Pawn);
		for (UMeshComponent* Mesh : Meshes)
		{
			ScanCharacterMeshes.Add(Mesh);
			PreviousCharacterCustomDepth.Add(Mesh->bRenderCustomDepth);
			Mesh->SetRenderCustomDepth(true);
		}
	}
	else
	{
		ActiveScanMaterial->SetVectorParameterValue(FMaterialParameters::StampOrigin, FLinearColor(ScanOrigin));
	}
	ActiveScanMaterial->SetVectorParameterValue(FMaterialParameters::ScanOrigin, FLinearColor(ScanOrigin));
	ActiveScanMaterial->SetScalarParameterValue(FMaterialParameters::ScanDuration, FMath::Max(ScanDuration, 0.1f));
	ActiveScanMaterial->SetScalarParameterValue(FMaterialParameters::ScanVisualRadius, FMath::Max(ScanVisualRadius, 1.0f));
	ActiveScanMaterial->SetScalarParameterValue(FMaterialParameters::ScanVisualFadeStartRadius,
		FMath::Clamp(ScanVisualFadeStartRadius, 0.0f, FMath::Max(ScanVisualRadius, 1.0f)));
	ActiveScanMaterial->SetScalarParameterValue(FMaterialParameters::ScanAfterglow,
		FMath::Max(ScanAfterglowDuration, 0.1f));
	PreviousPostProcessBlendWeight = ActiveScanCamera->PostProcessBlendWeight;
	ActiveScanCamera->SetPostProcessBlendWeight(1.0f);
	ActiveScanCamera->AddOrUpdateBlendable(ActiveScanMaterial, 1.0f);

	UpdateWaveVisualization();
}

void UTerScanComponent::CreateOrbitVisualization()
{
	if (!ActiveScanMaterial && !bExecutionOrbit)
	{
		return;
	}
	ActiveOrbitMeshes.Reserve(OrbitCount);
	ActiveOrbitMaterials.Reserve(OrbitCount);
	if (const ATerSuget* Suget = Cast<ATerSuget>(GetOwner()); Suget && ScanOrbitMaterial && OrbitBandMesh)
	{
		if (APawn* Pawn = ActiveRequestingPlayer->GetPawn())
		{
			const float GrowthScale = GetOrbitGrowthScale();
			for (int32 Index = 0; Index < OrbitCount; ++Index)
			{
				UStaticMeshComponent* ActiveOrbitMesh = AcquireVisualization(
					PooledOrbitMeshes, Index, Pawn, OrbitBandMesh, ScanOrbitMaterial);
				UMaterialInstanceDynamic* OrbitMaterial = CastChecked<UMaterialInstanceDynamic>(ActiveOrbitMesh->GetMaterial(0));
				ConfigureExitBlink(OrbitMaterial, SugetBlinkCount, SugetBlinkDuration, SugetBlinkStartDelay);
				VisualizationEndTime = FMath::Max(VisualizationEndTime,
					GetVisualExitTime(SugetBlinkStartDelay, SugetBlinkDuration));
				OrbitMaterial->SetVectorParameterValue(FMaterialParameters::ScanClock, MaterialClock);
				OrbitMaterial->SetScalarParameterValue(FMaterialParameters::SolidBand, static_cast<float>(Index));
				ActiveOrbitMesh->SetOnlyOwnerSee(true);
				// 255 is reserved for orbit lines, outside the target outline style range.
				ActiveOrbitMesh->SetRenderCustomDepth(true);
				ActiveOrbitMesh->SetCustomDepthStencilValue(TerCustomStencil::ScanOrbit);
				if (!ActiveOrbitMesh->IsRegistered())
				{
					ActiveOrbitMesh->SetupAttachment(Suget->GetSugetMesh(), TEXT("Body"));
				}
				else
				{
					ActiveOrbitMesh->AttachToComponent(Suget->GetSugetMesh(),
						FAttachmentTransformRules::KeepRelativeTransform, TEXT("Body"));
				}
				ActiveOrbitMesh->SetAbsolute(false, true, true);
				const float Height = Index == 0 ? ScanOrbitHeight : ScanOrbitHeight * 0.30f;
				const float Radius = ScanOrbitRadius * (Index == 0 ? 1.0f : (Index == 1 ? 0.85f : 0.95f));
				const float Offset = Index == 0 ? 0.0f : (Index == 1 ? 1.0f : -1.0f) * ScanOrbitHeight * 0.8f;
				ActiveOrbitMesh->SetRelativeLocation(FVector(0.0f, 0.0f, Offset));
				ActiveOrbitMesh->SetWorldScale3D(FVector(Radius * GrowthScale / 50.0f, Radius * GrowthScale / 50.0f,
					Height / 100.0f));
				if (!ActiveOrbitMesh->IsRegistered())
				{
					ActiveOrbitMesh->RegisterComponent();
				}
				ActiveOrbitMesh->SetVisibility(true);
				ActiveOrbitMeshes.Add(ActiveOrbitMesh);
				ActiveOrbitMaterials.Add(OrbitMaterial);
			}
		}
	}
	UpdateOrbitVisualization();
}

void UTerScanComponent::BeginExecutionOrbit(APlayerController* Player)
{
	if (!IsValid(Player) || !Player->IsLocalController()) return;
	CancelScan();
	bExecutionOrbit = true;
	ScanElapsed = 0.0f;
	ActiveRequestingPlayer = Player;
	VisualizationPawn = Player->GetPawn();
	MaterialClock = FLinearColor(GetWorld()->GetTimeSeconds(), 0, GetOwner()->CustomTimeDilation, 1);
	CreateOrbitVisualization();
	for (UMaterialInstanceDynamic* Material : ActiveOrbitMaterials)
		ConfigureExitBlink(Material, SugetBlinkCount, SugetBlinkDuration, 3600.0f);
	SetComponentTickEnabled(true);
}

void UTerScanComponent::EndExecutionOrbit()
{
	if (!bExecutionOrbit) return;
	bExecutionOrbit = false;
	CancelScan();
}

float UTerScanComponent::GetOrbitGrowthScale() const
{
	return FMath::Max(0.0f, ScanOrbitGrowCurve.GetRichCurveConst()->Eval(ScanElapsed));
}

bool UTerScanComponent::FindAmbientFloor(const FVector& Location, FHitResult& Hit) const
{
	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(TerScanAmbientFloor), true,
		ActiveRequestingPlayer->GetPawn());
	TraceParams.AddIgnoredActor(GetOwner());
	TArray<AActor*> AttachedActors;
	ActiveRequestingPlayer->GetPawn()->GetAttachedActors(AttachedActors, true, true);
	TraceParams.AddIgnoredActors(AttachedActors);
	FCollisionObjectQueryParams FloorObjects;
	FloorObjects.AddObjectTypesToQuery(ECC_WorldStatic);
	FloorObjects.AddObjectTypesToQuery(ECC_WorldDynamic);
	TArray<FHitResult> Hits;
	GetWorld()->LineTraceMultiByObjectType(Hits, Location,
		Location - FVector(0, 0, 2000), FloorObjects, TraceParams);
	for (const FHitResult& SurfaceHit : Hits)
	{
		const UPrimitiveComponent* Surface = SurfaceHit.GetComponent();
		if (SurfaceHit.IsValidBlockingHit() && Surface &&
			Surface->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block &&
			SurfaceHit.ImpactNormal.Z > 0.65f)
		{
			Hit = SurfaceHit;
			return true;
		}
	}
	return false;
}

void UTerScanComponent::CreateAmbientVisualization()
{
	APawn* Pawn = ActiveRequestingPlayer->GetPawn();
	if (!Pawn || !ScanAmbientMaterial || !OrbitBandMesh || !HologramPanelMesh)
	{
		return;
	}
	const FVector PlayerLocation = Pawn->GetActorLocation();
	ActiveAmbientMeshes.Reserve(1 + ProbeCount * 3);
	ActiveAmbientMaterials.Reserve(1 + ProbeCount * 3);
	AmbientArrivalTimes.Reserve(1 + ProbeCount * 3);
	AmbientModes.Reserve(1 + ProbeCount * 3);
	FHitResult FloorHit;
	if (FindAmbientFloor(PlayerLocation, FloorHit))
	{
		AddAmbientVisualization(0, EAmbientMode::PlayerBand, FTransform(FQuat::Identity,
			FloorHit.ImpactPoint + FVector(0, 0, 13),
			FVector(ScanFloorBandRadius / 50, ScanFloorBandRadius / 50, 0.24f)));
	}
	// Three alternating sets of eight candidates, starting close to the player.
	const int32 Pattern = AmbientPatternIndex++ % 3;
	const float FacingYaw = Pawn->GetActorRotation().Yaw;
	const float MaximumProbeRadius = 1025.0f + Pattern * 50.0f;
	for (int32 Index = 0; Index < ProbeCount; ++Index)
	{
		const int32 Candidate = Index * 3 + Pattern;
		const float Angle = FMath::DegreesToRadians(FacingYaw + (Index % 3) * 120.0f
			+ (Index / 3) * 30.0f + Pattern * 20.0f + 15.0f);
		const float Radius = 250.0f + FMath::Min(Index / 3, 1) * 700.0f
			+ Pattern * 50.0f + (Index % 2) * 75.0f;
		const FVector Location = PlayerLocation + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Radius;
		if (FVector::Distance(ScanOrigin, Location) > ScanVisualRadius || !FindAmbientFloor(Location, FloorHit))
		{
			continue;
		}
		const FVector Base = FloorHit.ImpactPoint;
		const float WaveArrival = FVector::Distance(ScanOrigin, Base) / FMath::Max(ScanVisualRadius, 1.0f)
			* FMath::Max(ScanDuration, 0.1f);
		// Spread nearby decorative probes across a half-second sweep from the player,
		// without revealing them before the full-range scan wave reaches the surface.
		const float ProbeArrival = FMath::Clamp(FVector::Dist2D(PlayerLocation, Base) / MaximumProbeRadius,
			0.0f, 1.0f) * 0.5f;
		const float Arrival = FMath::Max(WaveArrival, ProbeArrival);
		AddAmbientVisualization(1 + Index * 3, EAmbientMode::ProbeBand,
			FTransform(FRotationMatrix::MakeFromZ(FloorHit.ImpactNormal).ToQuat(),
				Base + FloorHit.ImpactNormal * 6.0f, FVector(0.9f, 0.9f, 0.10f)), Arrival + 0.30f, Candidate);
		AddAmbientVisualization(2 + Index * 3, EAmbientMode::ProbeBeam,
			FTransform(FQuat::Identity, Base + FVector(0, 0, 32.5f), FVector(0.012f, 0.012f, 0.65f)),
			Arrival, Candidate);
		AddAmbientVisualization(3 + Index * 3, EAmbientMode::ProbeDisplay,
			FTransform(FQuat::Identity, Base + FVector(0, 0, 70), FVector(1.368f, 0.864f, 1)), Arrival, Candidate);
	}
	UpdateAmbientVisualization();
}

void UTerScanComponent::AddAmbientVisualization(int32 PoolIndex, EAmbientMode Mode,
	const FTransform& WorldTransform, float Arrival, float Seed)
{
	APawn* Pawn = ActiveRequestingPlayer->GetPawn();
	// Stable role slots avoid swapping meshes when floor probes succeed in a different pattern.
	UStaticMeshComponent* Mesh = AcquireVisualization(PooledAmbientMeshes, PoolIndex,
		Pawn, Mode == EAmbientMode::ProbeDisplay ? HologramPanelMesh : OrbitBandMesh, ScanAmbientMaterial);
	UMaterialInstanceDynamic* Material = CastChecked<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
	if (Mode == EAmbientMode::PlayerBand)
	{
		ConfigureExitBlink(Material, PlayerBlinkCount, PlayerBlinkDuration,
			PlayerDotsBlinkStartDelay, PlayerLinesBlinkStartDelay);
		VisualizationEndTime = FMath::Max(VisualizationEndTime, Arrival + GetPlayerBandExitTime());
	}
	Material->SetScalarParameterValue(FMaterialParameters::AmbientMode, static_cast<float>(Mode));
	Material->SetScalarParameterValue(FMaterialParameters::AmbientSeed, Seed);
	Material->SetVectorParameterValue(FMaterialParameters::ScanClock, MaterialClock);
	Material->SetScalarParameterValue(FMaterialParameters::ScanArrival, Arrival);
	Material->SetScalarParameterValue(FMaterialParameters::AmbientDisplayRise,
		ScanDisplayRiseCurve.GetRichCurveConst()->Eval(0.0f));
	Material->SetVectorParameterValue(FMaterialParameters::AmbientColor, Mode >= EAmbientMode::ProbeBeam
		? FLinearColor(1.2f, 1.1f, 0.48f) : FLinearColor(0.12f, 1.4f, 2.4f));
	Mesh->SetOnlyOwnerSee(true);
	Mesh->SetRenderCustomDepth(true);
	Mesh->SetCustomDepthStencilValue(TerCustomStencil::ScanOrbit);
	if (!Mesh->IsRegistered())
	{
		Mesh->RegisterComponent();
	}
	Mesh->SetWorldTransform(WorldTransform);
	Mesh->SetVisibility(false);
	ActiveAmbientMeshes.Add(Mesh);
	ActiveAmbientMaterials.Add(Material);
	AmbientArrivalTimes.Add(Arrival);
	AmbientModes.Add(Mode);
}

float UTerScanComponent::GetPlayerBandExitTime() const
{
	return GetVisualExitTime(FMath::Max(PlayerDotsBlinkStartDelay, PlayerLinesBlinkStartDelay),
		PlayerBlinkDuration);
}

float UTerScanComponent::GetVisualExitTime(float StartTime, float Duration)
{
	return FMath::Max(StartTime, 0.0f) + FMath::Max(Duration, 0.01f);
}

void UTerScanComponent::ConfigureExitBlink(UMaterialInstanceDynamic* Material, int32 Count, float Duration,
	float StartTime, float SecondaryStartTime)
{
	// Transfer fixed exit settings once per pulse; the shader uses the existing game-time clock.
	Material->SetVectorParameterValue(FMaterialParameters::ScanExitBlink,
		FLinearColor(FMath::Max(1, Count), FMath::Max(Duration, 0.01f),
			FMath::Max(StartTime, 0.0f), FMath::Max(SecondaryStartTime, 0.0f)));
}

void UTerScanComponent::UpdateMaterialClock(float DeltaTime)
{
	const float WorldTime = static_cast<float>(GetWorld()->GetTimeSeconds());
	const float WorldDelta = GetWorld()->GetDeltaSeconds();
	const float Rate = WorldDelta > UE_SMALL_NUMBER ? DeltaTime / WorldDelta : MaterialClock.B;
	const float PredictedElapsed = (WorldTime - MaterialClock.R) * MaterialClock.B + MaterialClock.G;
	// Game-time clocks pause and dilate with the world. Re-anchor only for owner dilation changes or clock drift.
	if (FMath::IsNearlyEqual(Rate, MaterialClock.B) && FMath::IsNearlyEqual(PredictedElapsed, ScanElapsed, 0.001f))
	{
		return;
	}
	MaterialClock = FLinearColor(WorldTime, ScanElapsed, Rate, 1.0f);
	SynchronizeMaterialClock(ActiveScanMaterial);
	if (!bFaceVisualizationFinished)
	{
		SynchronizeMaterialClock(ActiveFaceMaterial);
	}
	for (UMaterialInstanceDynamic* Material : ActiveOrbitMaterials)
	{
		SynchronizeMaterialClock(Material);
	}
	for (UMaterialInstanceDynamic* Material : ActiveAmbientMaterials)
	{
		SynchronizeMaterialClock(Material);
	}
}

void UTerScanComponent::SynchronizeMaterialClock(UMaterialInstanceDynamic* Material) const
{
	if (IsValid(Material))
	{
		Material->SetVectorParameterValue(FMaterialParameters::ScanClock, MaterialClock);
	}
}

void UTerScanComponent::UpdateAmbientVisualization(float DeltaTime)
{
	if (ActiveAmbientMeshes.IsEmpty())
	{
		return;
	}
	const float PlayerBandExitTime = GetPlayerBandExitTime();
	FVector CameraLocation;
	FRotator CameraRotation;
	ActiveRequestingPlayer->GetPlayerViewPoint(CameraLocation, CameraRotation);
	for (int32 Index = 0; Index < ActiveAmbientMeshes.Num(); ++Index)
	{
		UStaticMeshComponent* Mesh = ActiveAmbientMeshes[Index];
		if (!IsValid(Mesh))
		{
			continue;
		}
		const float Age = ScanElapsed - AmbientArrivalTimes[Index];
		const float EndTime = AmbientModes[Index] == EAmbientMode::PlayerBand ? PlayerBandExitTime : AmbientLifetime;
		if (Age >= EndTime)
		{
			// Return once: pooled decorations stay registered but leave all active update paths.
			ReturnVisualization(Mesh);
			ActiveAmbientMeshes[Index] = nullptr;
			ActiveAmbientMaterials[Index] = nullptr;
			continue;
		}
		if (Age < 0.0f) continue;
		if (AmbientModes[Index] <= EAmbientMode::ProbeBand && (Age <= 1.0f || Age - DeltaTime < 1.0f))
		{
			const float GrowDuration = 1.0f;
			const float Progress = FMath::Clamp(Age / GrowDuration, 0.0f, 1.0f);
			const float Remaining = 1.0f - Progress;
			const float Growth = FMath::Lerp(0.55f,
				1.0f, 1.0f - Remaining * Remaining * Remaining);
			const float RadiusScale = AmbientModes[Index] == EAmbientMode::PlayerBand ? ScanFloorBandRadius / 50.0f : 0.9f;
			Mesh->SetWorldScale3D(FVector(RadiusScale * Growth, RadiusScale * Growth,
				AmbientModes[Index] == EAmbientMode::PlayerBand ? 0.24f : 0.10f));
		}
		if (AmbientModes[Index] == EAmbientMode::ProbeDisplay)
		{
			ActiveAmbientMaterials[Index]->SetScalarParameterValue(FMaterialParameters::AmbientDisplayRise,
				ScanDisplayRiseCurve.GetRichCurveConst()->Eval(FMath::Max(Age, 0.0f)));
			Mesh->SetWorldRotation(FRotationMatrix::MakeFromZY(
				CameraLocation - Mesh->GetComponentLocation(), FVector::UpVector).Rotator());
		}
		else if (AmbientModes[Index] != EAmbientMode::ProbeBand)
		{
			if (AmbientModes[Index] == EAmbientMode::PlayerBand)
			{
				FHitResult FloorHit;
				APawn* Pawn = ActiveRequestingPlayer->GetPawn();
				if (!Pawn || !FindAmbientFloor(Pawn->GetActorLocation(), FloorHit))
				{
					Mesh->SetVisibility(false);
					continue;
				}
				Mesh->SetWorldLocation(FloorHit.ImpactPoint + FVector(0, 0, 13));
			}
			// The player ribbon's dots stay fixed; its rails rotate independently in the material.
			Mesh->SetWorldRotation(FRotator(0, AmbientModes[Index] == EAmbientMode::PlayerBand ? 0.0f : -Age * 28.0f, 0));
		}
		Mesh->SetVisibility(true);
	}
}

void UTerScanComponent::UpdateOrbitVisualization()
{
	if (!ActiveOrbitMeshes.IsEmpty())
	{
		if (ScanElapsed >= GetVisualExitTime(SugetBlinkStartDelay, SugetBlinkDuration))
		{
			for (UStaticMeshComponent* Mesh : ActiveOrbitMeshes)
			{
				ReturnVisualization(Mesh);
			}
			ActiveOrbitMeshes.Reset();
			ActiveOrbitMaterials.Reset();
		}
		else
		{
			const float GrowthScale = GetOrbitGrowthScale();
			// Hold 0.3s, turn 180 degrees over 0.15s, hold 0.3s, then reverse 180 degrees over 0.15s.
			const float OrbitAngle = 180.0f * FMath::Clamp((ScanElapsed - 0.3f) / 0.15f, 0.0f, 1.0f)
				- 180.0f * FMath::Clamp((ScanElapsed - 0.75f) / 0.15f, 0.0f, 1.0f);
			for (int32 Index = 0; Index < ActiveOrbitMeshes.Num(); ++Index)
			{
				UStaticMeshComponent* Mesh = ActiveOrbitMeshes[Index];
				if (!IsValid(Mesh))
				{
					continue;
				}
				// The lower data band keeps its original constant forward rotation.
				// The center holds until 1.2s, then turns forward at 1200 degrees/s until 1.9s.
				const float CenterFinishAngle = 1200.0f * FMath::Clamp(ScanElapsed - 1.2f, 0.0f, 0.7f);
				const float Yaw = Index == 2 ? 18.0f * ScanElapsed
					: (Index == 0 ? -OrbitAngle - CenterFinishAngle : OrbitAngle);
				Mesh->SetWorldRotation(FRotator(0.0f, Yaw, 0.0f));
				const float Height = Index == 0 ? ScanOrbitHeight : ScanOrbitHeight * 0.30f;
				const float Radius = ScanOrbitRadius * (Index == 0 ? 1.0f : (Index == 1 ? 0.85f : 0.95f));
				Mesh->SetWorldScale3D(FVector(Radius * GrowthScale / 50.0f,
					Radius * GrowthScale / 50.0f, Height / 100.0f));
			}
		}
	}
}

void UTerScanComponent::UpdateWaveVisualization()
{
	if (!IsValid(ActiveScanMaterial))
	{
		return;
	}

	if (IsValid(ActiveRequestingPlayer))
	{
		if (APawn* Pawn = ActiveRequestingPlayer->GetPawn())
		{
			ActiveScanMaterial->SetVectorParameterValue(FMaterialParameters::PlayerOrigin,
				FLinearColor(Pawn->GetActorLocation()));
		}
	}
}

void UTerScanComponent::RevealReachedTargets(float CurrentRadius)
{
	while (NextResultIndex < PendingResults.Num() && PendingResults[NextResultIndex].Distance <= CurrentRadius)
	{
		const FTerScanResult& Result = PendingResults[NextResultIndex++];
		if (!IsValid(Result.TargetActor) || !IsValid(Result.ScannableComponent) || !Result.ScannableComponent->IsScanEnabled())
		{
			continue;
		}

		RevealedResults.Add(Result);
		if (MarkerWidget)
		{
			MarkerWidget->RevealTarget(Result.ScannableComponent, ScanMarkerDuration,
				ScanExitBlinkDuration, ScanExitBlinkCount);
		}
		OnScanTargetRevealed.Broadcast(ActiveRequestingPlayer, Result);
	}
}

void UTerScanComponent::CreateFaceVisualization()
{
	bFaceVisualizationFinished = false;
	if (ScanFaceDisplay == ETerScanFaceDisplay::None)
	{
		return;
	}
	UTerSugetFaceComponent* Face = GetOwner()->FindComponentByClass<UTerSugetFaceComponent>();
	if (!Face || !Face->InitializeFace())
	{
		return;
	}
	if (ScanFaceDisplay == ETerScanFaceDisplay::HologramPanel)
	{
		if (!Face->FaceMesh || !ScanFacePanelMaterial || !HologramPanelMesh)
		{
			return;
		}
		ActiveFacePanel = AcquireVisualization(PooledFacePanels, 0,
			GetOwner(), HologramPanelMesh, ScanFacePanelMaterial);
		ActiveFaceMaterial = CastChecked<UMaterialInstanceDynamic>(ActiveFacePanel->GetMaterial(0));
		if (!ActiveFacePanel->IsRegistered())
		{
			ActiveFacePanel->SetupAttachment(Face->FaceMesh);
		}
		else
		{
			ActiveFacePanel->AttachToComponent(Face->FaceMesh, FAttachmentTransformRules::KeepRelativeTransform);
		}
		ActiveFacePanel->SetRelativeLocation(ScanFacePanelOffset);
		// Match the Plane's UV orientation to SugetBotVisor's local +Y face.
		ActiveFacePanel->SetRelativeRotation(FRotationMatrix::MakeFromXY(
			FVector::ForwardVector, -FVector::UpVector).Rotator());
		ActiveFacePanel->SetRelativeScale3D(FVector(
			FMath::Max(ScanFacePanelSize.X, 1.0) / 100.0,
			FMath::Max(ScanFacePanelSize.Y, 1.0) / 100.0, 1.0));
		if (!ActiveFacePanel->IsRegistered())
		{
			ActiveFacePanel->RegisterComponent();
		}
		ActiveFacePanel->SetVisibility(true);
	}
	else
	{
		ActiveFaceMaterial = Face->GetFaceMaterial();
	}
	if (ActiveFaceMaterial)
	{
		ActiveFaceMaterial->SetVectorParameterValue(FMaterialParameters::ScanClock, MaterialClock);
		ActiveFaceMaterial->SetScalarParameterValue(FMaterialParameters::ScanDisplayDuration, FMath::Max(ScanDuration, 0.1f));
		ActiveFaceMaterial->SetScalarParameterValue(FMaterialParameters::ScanDisplayMode,
			ScanFaceDisplay == ETerScanFaceDisplay::EyesOverlay ? 0.0f :
			ScanFaceDisplay == ETerScanFaceDisplay::AnalysisScreen ? 1.0f : 2.0f);
		UpdateFaceVisualization();
	}
}

void UTerScanComponent::UpdateFaceVisualization()
{
	if (!IsValid(ActiveFaceMaterial) || bFaceVisualizationFinished)
	{
		return;
	}
	const float Duration = FMath::Max(ScanDuration, 0.1f);
	const float FadeIn = FMath::Clamp(GetOrbitGrowthScale(), 0.0f, 1.0f);
	const float FadeOut = 1.0f - FMath::Clamp((ScanElapsed - Duration) / 0.25f, 0.0f, 1.0f);
	ActiveFaceMaterial->SetScalarParameterValue(FMaterialParameters::ScanDisplayActive, FadeIn * FadeOut);
	bFaceVisualizationFinished = ScanElapsed >= Duration + 0.25f;
}

void UTerScanComponent::ClearFaceVisualization()
{
	if (IsValid(ActiveFaceMaterial))
	{
		ActiveFaceMaterial->SetScalarParameterValue(FMaterialParameters::ScanDisplayActive, 0.0f);
	}
	ReturnVisualization(ActiveFacePanel);
	ActiveFacePanel = nullptr;
	ActiveFaceMaterial = nullptr;
	bFaceVisualizationFinished = false;
}

void UTerScanComponent::FinishScan()
{
	APlayerController* RequestingPlayer = ActiveRequestingPlayer;
	const TArray<FTerScanResult> CompletedResults = RevealedResults;
	bTargetsCompleted = true;
	OnScanCompleted.Broadcast(RequestingPlayer, CompletedResults);
}

void UTerScanComponent::CancelScan()
{
	ClearFaceVisualization();
	for (UStaticMeshComponent* Mesh : ActiveAmbientMeshes)
	{
		ReturnVisualization(Mesh);
	}
	ActiveAmbientMeshes.Reset();
	ActiveAmbientMaterials.Reset();
	AmbientArrivalTimes.Reset();
	AmbientModes.Reset();
	for (UStaticMeshComponent* Mesh : ActiveOrbitMeshes)
	{
		ReturnVisualization(Mesh);
	}
	ActiveOrbitMeshes.Reset();
	ActiveOrbitMaterials.Reset();
	for (int32 Index = 0; Index < ScanCharacterMeshes.Num(); ++Index)
	{
		if (UMeshComponent* Mesh = ScanCharacterMeshes[Index].Get())
		{
			Mesh->SetRenderCustomDepth(PreviousCharacterCustomDepth[Index]);
		}
	}
	ScanCharacterMeshes.Reset();
	PreviousCharacterCustomDepth.Reset();
	bScanActive = false;
	SetComponentTickEnabled(false);
	if (IsValid(ActiveScanCamera) && IsValid(ActiveScanMaterial))
	{
		ActiveScanCamera->RemoveBlendable(ActiveScanMaterial);
		ActiveScanCamera->SetPostProcessBlendWeight(MarkerWidget && MarkerWidget->HasMarkers() ?
			1.0f : PreviousPostProcessBlendWeight);
	}
	ActiveScanMaterial = nullptr;
	ActiveScanCamera = nullptr;
	ActiveRequestingPlayer = nullptr;
	PendingResults.Reset();
	RevealedResults.Reset();
	ScanElapsed = 0.0f;
	NextResultIndex = 0;
	bTargetsCompleted = false;
}

UStaticMeshComponent* UTerScanComponent::AcquireVisualization(TArray<TObjectPtr<UStaticMeshComponent>>& Pool,
	int32 Index, AActor* ComponentOwner, UStaticMesh* MeshAsset, UMaterialInterface* MaterialParent)
{
	if (Pool.Num() <= Index) Pool.SetNum(Index + 1);
	UStaticMeshComponent* Mesh = Pool[Index];
	if (!IsValid(Mesh))
	{
		Mesh = NewObject<UStaticMeshComponent>(ComponentOwner);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCastShadow(false);
		Mesh->SetComponentTickEnabled(false);
		Mesh->SetVisibility(false);
		Pool[Index] = Mesh;
	}
	Mesh->SetStaticMesh(MeshAsset);
	UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
	if (!IsValid(Material) || Material->Parent != MaterialParent)
	{
		Material = UMaterialInstanceDynamic::Create(MaterialParent, this);
		Mesh->SetMaterial(0, Material);
	}
	return Mesh;
}

void UTerScanComponent::ReturnVisualization(UStaticMeshComponent* Mesh)
{
	if (!IsValid(Mesh))
	{
		return;
	}
	Mesh->SetVisibility(false);
	// Registered hidden orbit/face panels must not keep following their animated parent while pooled.
	if (Mesh->GetAttachParent())
	{
		Mesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	}
}

void UTerScanComponent::ReleaseVisualizationPool()
{
	DestroyVisualizationMeshes(PooledOrbitMeshes);
	DestroyVisualizationMeshes(PooledAmbientMeshes);
	DestroyVisualizationMeshes(PooledFacePanels);
	PooledScanMaterial = nullptr;
	VisualizationPawn.Reset();
}

void UTerScanComponent::DestroyVisualizationMeshes(TArray<TObjectPtr<UStaticMeshComponent>>& Pool)
{
	for (UStaticMeshComponent* Mesh : Pool)
	{
		if (IsValid(Mesh))
		{
			Mesh->DestroyComponent();
		}
	}
	Pool.Reset();
}
