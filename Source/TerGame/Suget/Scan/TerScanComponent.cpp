#include "Suget/Scan/TerScanComponent.h"

#include "Suget/Scan/TerScannableComponent.h"
#include "UI/Scan/TerScanMarkerWidget.h"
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

	ScanOrigin = Scanner->GetActorLocation();
	ScanElapsed = 0.0f;
	NextResultIndex = 0;
	bTargetsCompleted = false;
	ActiveRequestingPlayer = RequestingPlayer;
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
	PendingResults = GatherScanResults(RequestingPlayer);
	RevealedResults.Reset(PendingResults.Num());
	bScanActive = true;
	CreateWaveVisualization();
	CreateAmbientVisualization();
	CreateFaceVisualization();
	SetComponentTickEnabled(true);
	return true;
}

void UTerScanComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelScan();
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

	const ATerSuget* Suget = Cast<ATerSuget>(GetOwner());
	if (!bScanActive || !IsValid(ActiveRequestingPlayer) || !ActiveRequestingPlayer->IsLocalController() ||
		(Suget && !Suget->CanScan()))
	{
		CancelScan();
		return;
	}

	ScanElapsed += DeltaTime;
	const float Progress = FMath::Clamp(ScanElapsed / FMath::Max(ScanDuration, 0.1f), 0.0f, 1.0f);
	const float CurrentRadius = FMath::Max(ScanVisualRadius, 1.0f) * Progress;
	UpdateWaveVisualization();
	UpdateAmbientVisualization();
	UpdateFaceVisualization();
	if (!bTargetsCompleted)
	{
		RevealReachedTargets(FMath::Min(CurrentRadius, ScanRadius));
		if (CurrentRadius >= ScanRadius || Progress >= 1.0f)
		{
			FinishScan();
		}
	}

	if (ScanElapsed >= FMath::Max(ScanDuration, 0.1f) + FMath::Max(ScanAfterglowDuration, 0.1f))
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
		if (!Scannable)
		{
			continue;
		}

		const FVector ScanLocation = Scannable->GetScanWorldLocation();
		const float Distance = FVector::Distance(ScanOrigin, ScanLocation);
		if (Distance > ScanRadius)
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
		if (!Mesh || !Material) return;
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
		Component->SetCustomDepthStencilValue(255);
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

	ActiveScanMaterial = UMaterialInstanceDynamic::Create(ScanSurfaceMaterial, this);
	ActiveScanMaterial->SetVectorParameterValue(TEXT("StampOrigin"), FLinearColor(ScanOrigin));
	if (APawn* Pawn = ActiveRequestingPlayer->GetPawn())
	{
		// Freeze the cylinder center at launch so stamped lines stay on their original surfaces.
		ActiveScanMaterial->SetVectorParameterValue(TEXT("StampOrigin"), FLinearColor(Pawn->GetActorLocation()));
		TInlineComponentArray<UMeshComponent*> Meshes(Pawn);
		for (UMeshComponent* Mesh : Meshes)
		{
			ScanCharacterMeshes.Add(Mesh);
			PreviousCharacterCustomDepth.Add(Mesh->bRenderCustomDepth);
			Mesh->SetRenderCustomDepth(true);
		}
	}
	ActiveScanMaterial->SetVectorParameterValue(TEXT("ScanOrigin"), FLinearColor(ScanOrigin));
	ActiveScanMaterial->SetScalarParameterValue(TEXT("ScanDuration"), FMath::Max(ScanDuration, 0.1f));
	ActiveScanMaterial->SetScalarParameterValue(TEXT("ScanVisualRadius"), FMath::Max(ScanVisualRadius, 1.0f));
	ActiveScanMaterial->SetScalarParameterValue(TEXT("ScanVisualFadeStartRadius"),
		FMath::Clamp(ScanVisualFadeStartRadius, 0.0f, FMath::Max(ScanVisualRadius, 1.0f)));
	ActiveScanMaterial->SetScalarParameterValue(TEXT("ScanAfterglow"), FMath::Max(ScanAfterglowDuration, 0.1f));
	PreviousPostProcessBlendWeight = ActiveScanCamera->PostProcessBlendWeight;
	ActiveScanCamera->SetPostProcessBlendWeight(1.0f);
	ActiveScanCamera->AddOrUpdateBlendable(ActiveScanMaterial, 1.0f);
	if (const ATerSuget* Suget = Cast<ATerSuget>(GetOwner()); Suget && ScanOrbitMaterial && OrbitBandMesh)
	{
		if (APawn* Pawn = ActiveRequestingPlayer->GetPawn())
		{
			const float GrowthScale = GetOrbitGrowthScale();
			for (int32 Index = 0; Index < 3; ++Index)
			{
				UMaterialInstanceDynamic* OrbitMaterial = UMaterialInstanceDynamic::Create(ScanOrbitMaterial, this);
				OrbitMaterial->SetScalarParameterValue(TEXT("SolidBand"), static_cast<float>(Index));
				UStaticMeshComponent* ActiveOrbitMesh = NewObject<UStaticMeshComponent>(Pawn);
				ActiveOrbitMesh->SetStaticMesh(OrbitBandMesh);
				ActiveOrbitMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				ActiveOrbitMesh->SetGenerateOverlapEvents(false);
				ActiveOrbitMesh->SetCastShadow(false);
				ActiveOrbitMesh->SetOnlyOwnerSee(true);
				// 255 is reserved for orbit lines, outside the target outline style range.
				ActiveOrbitMesh->SetRenderCustomDepth(true);
				ActiveOrbitMesh->SetCustomDepthStencilValue(255);
				ActiveOrbitMesh->SetupAttachment(Suget->GetSugetMesh(), TEXT("Body"));
				ActiveOrbitMesh->SetAbsolute(false, true, true);
				const float Height = Index == 0 ? ScanOrbitHeight : ScanOrbitHeight * 0.30f;
				const float Radius = ScanOrbitRadius * (Index == 0 ? 1.0f : (Index == 1 ? 0.85f : 0.95f));
				const float Offset = Index == 0 ? 0.0f : (Index == 1 ? 1.0f : -1.0f) * ScanOrbitHeight * 0.8f;
				ActiveOrbitMesh->SetRelativeLocation(FVector(0.0f, 0.0f, Offset));
				ActiveOrbitMesh->SetWorldScale3D(FVector(Radius * GrowthScale / 50.0f, Radius * GrowthScale / 50.0f,
					Height / 100.0f));
				ActiveOrbitMesh->SetMaterial(0, OrbitMaterial);
				ActiveOrbitMesh->RegisterComponent();
				ActiveOrbitMeshes.Add(ActiveOrbitMesh);
				ActiveOrbitMaterials.Add(OrbitMaterial);
			}
		}
	}
	UpdateWaveVisualization();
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
	auto AddVisual = [&](int32 Mode, const FVector& Location, const FVector& Scale, float Arrival, float Seed,
		const FVector& SurfaceNormal)
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(ScanAmbientMaterial, this);
		Material->SetScalarParameterValue(TEXT("AmbientMode"), static_cast<float>(Mode));
		Material->SetScalarParameterValue(TEXT("AmbientSeed"), Seed);
		Material->SetScalarParameterValue(TEXT("AmbientElapsed"), -Arrival);
		Material->SetScalarParameterValue(TEXT("AmbientDisplayRise"), ScanDisplayRiseCurve.GetRichCurveConst()->Eval(0.0f));
		Material->SetVectorParameterValue(TEXT("AmbientColor"), Mode >= 2
			? FLinearColor(1.2f, 1.1f, 0.48f) : FLinearColor(0.12f, 1.4f, 2.4f));
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Pawn);
		Mesh->SetStaticMesh(Mode == 3 ? HologramPanelMesh : OrbitBandMesh);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCastShadow(false);
		Mesh->SetOnlyOwnerSee(true);
		Mesh->SetRenderCustomDepth(true);
		Mesh->SetCustomDepthStencilValue(255);
		Mesh->SetMaterial(0, Material);
		Mesh->RegisterComponent();
		Mesh->SetWorldLocation(Location);
		Mesh->SetWorldScale3D(Scale);
		ActiveAmbientMeshes.Add(Mesh);
		ActiveAmbientMaterials.Add(Material);
		AmbientArrivalTimes.Add(Arrival);
		AmbientModes.Add(Mode);
		AmbientSurfaceNormals.Add(SurfaceNormal);
	};
	FHitResult FloorHit;
	if (FindAmbientFloor(PlayerLocation, FloorHit))
	{
		AddVisual(0, FloorHit.ImpactPoint + FVector(0, 0, 13),
			FVector(ScanFloorBandRadius / 50, ScanFloorBandRadius / 50, 0.24f), 0, 0, FloorHit.ImpactNormal);
	}
	// Three alternating sets of eight candidates, starting close to the player.
	const int32 Pattern = AmbientPatternIndex++ % 3;
	const float FacingYaw = Pawn->GetActorRotation().Yaw;
	const float MaximumProbeRadius = 1025.0f + Pattern * 50.0f;
	for (int32 Index = 0; Index < 8; ++Index)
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
		AddVisual(1, Base + FloorHit.ImpactNormal * 6.0f, FVector(0.9f, 0.9f, 0.10f),
			Arrival + 0.30f, Candidate, FloorHit.ImpactNormal);
		AddVisual(2, Base + FVector(0, 0, 32.5f), FVector(0.012f, 0.012f, 0.65f), Arrival, Candidate, FVector::UpVector);
		AddVisual(3, Base + FVector(0, 0, 70), FVector(1.368f, 0.864f, 1), Arrival, Candidate, FVector::UpVector);
	}
	UpdateAmbientVisualization();
}

void UTerScanComponent::UpdateAmbientVisualization()
{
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
		ActiveAmbientMaterials[Index]->SetScalarParameterValue(TEXT("AmbientElapsed"), Age);
		if (AmbientModes[Index] <= 1)
		{
			const float GrowDuration = 1.0f;
			const float Progress = FMath::Clamp(Age / GrowDuration, 0.0f, 1.0f);
			const float Remaining = 1.0f - Progress;
			const float Growth = FMath::Lerp(0.55f,
				1.0f, 1.0f - Remaining * Remaining * Remaining);
			const float RadiusScale = AmbientModes[Index] == 0 ? ScanFloorBandRadius / 50.0f : 0.9f;
			Mesh->SetWorldScale3D(FVector(RadiusScale * Growth, RadiusScale * Growth,
				AmbientModes[Index] == 0 ? 0.24f : 0.10f));
		}
		if (AmbientModes[Index] == 3)
		{
			ActiveAmbientMaterials[Index]->SetScalarParameterValue(TEXT("AmbientDisplayRise"),
				ScanDisplayRiseCurve.GetRichCurveConst()->Eval(FMath::Max(Age, 0.0f)));
			Mesh->SetWorldRotation(FRotationMatrix::MakeFromZY(
				CameraLocation - Mesh->GetComponentLocation(), FVector::UpVector).Rotator());
		}
		else if (AmbientModes[Index] == 1)
		{
			Mesh->SetWorldRotation(FRotationMatrix::MakeFromZ(AmbientSurfaceNormals[Index]).ToQuat());
		}
		else
		{
			if (AmbientModes[Index] == 0)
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
			Mesh->SetWorldRotation(FRotator(0, AmbientModes[Index] == 0 ? 0.0f : -Age * 28.0f, 0));
		}
		Mesh->SetVisibility(Age >= 0 && Age < 2.6f);
	}
}

void UTerScanComponent::UpdateWaveVisualization()
{
	if (!ActiveOrbitMeshes.IsEmpty())
	{
		if (ScanElapsed >= 2.4f)
		{
			for (UStaticMeshComponent* Mesh : ActiveOrbitMeshes)
			{
				if (IsValid(Mesh))
				{
					Mesh->DestroyComponent();
				}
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
				ActiveOrbitMaterials[Index]->SetScalarParameterValue(TEXT("OrbitElapsed"), ScanElapsed);
			}
		}
	}
	if (!IsValid(ActiveScanMaterial))
	{
		return;
	}

	ActiveScanMaterial->SetScalarParameterValue(TEXT("ScanElapsed"), ScanElapsed);
	if (IsValid(ActiveRequestingPlayer))
	{
		if (APawn* Pawn = ActiveRequestingPlayer->GetPawn())
		{
			ActiveScanMaterial->SetVectorParameterValue(TEXT("PlayerOrigin"), FLinearColor(Pawn->GetActorLocation()));
		}
	}
}

void UTerScanComponent::RevealReachedTargets(float CurrentRadius)
{
	while (NextResultIndex < PendingResults.Num() && PendingResults[NextResultIndex].Distance <= CurrentRadius)
	{
		const FTerScanResult& Result = PendingResults[NextResultIndex++];
		if (!IsValid(Result.TargetActor) || !IsValid(Result.ScannableComponent))
		{
			continue;
		}

		RevealedResults.Add(Result);
		if (MarkerWidget)
		{
			MarkerWidget->RevealTarget(Result.ScannableComponent, ScanMarkerDuration);
		}
		OnScanTargetRevealed.Broadcast(ActiveRequestingPlayer, Result);
	}
}

void UTerScanComponent::CreateFaceVisualization()
{
	if (ScanFaceDisplay == ETerScanFaceDisplay::None) return;
	UTerSugetFaceComponent* Face = GetOwner()->FindComponentByClass<UTerSugetFaceComponent>();
	if (!Face || !Face->InitializeFace()) return;
	if (ScanFaceDisplay == ETerScanFaceDisplay::HologramPanel)
	{
		if (!Face->FaceMesh || !ScanFacePanelMaterial || !HologramPanelMesh) return;
		ActiveFaceMaterial = UMaterialInstanceDynamic::Create(ScanFacePanelMaterial, this);
		ActiveFacePanel = NewObject<UStaticMeshComponent>(GetOwner());
		ActiveFacePanel->SetStaticMesh(HologramPanelMesh);
		ActiveFacePanel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ActiveFacePanel->SetGenerateOverlapEvents(false);
		ActiveFacePanel->SetCastShadow(false);
		ActiveFacePanel->SetupAttachment(Face->FaceMesh);
		ActiveFacePanel->SetRelativeLocation(ScanFacePanelOffset);
		// Match the Plane's UV orientation to SugetBotVisor's local +Y face.
		ActiveFacePanel->SetRelativeRotation(FRotationMatrix::MakeFromXY(
			FVector::ForwardVector, -FVector::UpVector).Rotator());
		ActiveFacePanel->SetRelativeScale3D(FVector(
			FMath::Max(ScanFacePanelSize.X, 1.0) / 100.0,
			FMath::Max(ScanFacePanelSize.Y, 1.0) / 100.0, 1.0));
		ActiveFacePanel->SetMaterial(0, ActiveFaceMaterial);
		ActiveFacePanel->RegisterComponent();
	}
	else
	{
		ActiveFaceMaterial = Face->GetFaceMaterial();
	}
	if (ActiveFaceMaterial)
	{
		ActiveFaceMaterial->SetScalarParameterValue(TEXT("ScanDisplayMode"),
			ScanFaceDisplay == ETerScanFaceDisplay::EyesOverlay ? 0.0f :
			ScanFaceDisplay == ETerScanFaceDisplay::AnalysisScreen ? 1.0f : 2.0f);
		UpdateFaceVisualization();
	}
}

void UTerScanComponent::UpdateFaceVisualization()
{
	if (!IsValid(ActiveFaceMaterial)) return;
	const float Duration = FMath::Max(ScanDuration, 0.1f);
	const float FadeIn = FMath::Clamp(GetOrbitGrowthScale(), 0.0f, 1.0f);
	const float FadeOut = 1.0f - FMath::Clamp((ScanElapsed - Duration) / 0.25f, 0.0f, 1.0f);
	ActiveFaceMaterial->SetScalarParameterValue(TEXT("ScanDisplayActive"), FadeIn * FadeOut);
	ActiveFaceMaterial->SetScalarParameterValue(TEXT("ScanDisplayElapsed"), ScanElapsed);
	ActiveFaceMaterial->SetScalarParameterValue(TEXT("ScanDisplayProgress"),
		FMath::Clamp(ScanElapsed / Duration, 0.0f, 1.0f));
}

void UTerScanComponent::ClearFaceVisualization()
{
	if (IsValid(ActiveFaceMaterial))
	{
		ActiveFaceMaterial->SetScalarParameterValue(TEXT("ScanDisplayActive"), 0.0f);
	}
	if (IsValid(ActiveFacePanel)) ActiveFacePanel->DestroyComponent();
	ActiveFacePanel = nullptr;
	ActiveFaceMaterial = nullptr;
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
		if (IsValid(Mesh))
		{
			Mesh->DestroyComponent();
		}
	}
	ActiveAmbientMeshes.Reset();
	ActiveAmbientMaterials.Reset();
	AmbientArrivalTimes.Reset();
	AmbientModes.Reset();
	AmbientSurfaceNormals.Reset();
	for (UStaticMeshComponent* Mesh : ActiveOrbitMeshes)
	{
		if (IsValid(Mesh))
		{
			Mesh->DestroyComponent();
		}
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
