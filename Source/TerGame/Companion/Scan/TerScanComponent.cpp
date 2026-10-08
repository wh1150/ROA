#include "Companion/Scan/TerScanComponent.h"

#include "Companion/Scan/TerScannableComponent.h"
#include "UI/Scan/TerScanMarkerWidget.h"
#include "Companion/TerSuget.h"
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
#include "UObject/ConstructorHelpers.h"

UTerScanComponent::UTerScanComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;

	// Preserve the previous quadratic ease-in as editable inline keys and tangents.
	FRichCurveKey StartKey(0.0f, 0.0f, 0.0f, 0.0f, RCIM_Cubic);
	FRichCurveKey EndKey(1.0f, 1.0f, 2.0f, 2.0f, RCIM_Cubic);
	StartKey.TangentMode = RCTM_User;
	EndKey.TangentMode = RCTM_User;
	ScanOrbitGrowCurve.GetRichCurve()->SetKeys({StartKey, EndKey});

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> WaveMaterial(
		TEXT("/Game/Ter/Companion/Scan/M_ScanSurface.M_ScanSurface"));
	if (WaveMaterial.Succeeded())
	{
		ScanSurfaceMaterial = WaveMaterial.Object;
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> OrbitMaterial(
		TEXT("/Game/Ter/Companion/Scan/M_ScanOrbit.M_ScanOrbit"));
	if (OrbitMaterial.Succeeded())
	{
		ScanOrbitMaterial = OrbitMaterial.Object;
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		OrbitBandMesh = Cylinder.Object;
	}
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
	if (!MarkerWidget)
	{
		MarkerWidget = CreateWidget<UTerScanMarkerWidget>(RequestingPlayer);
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

void UTerScanComponent::FinishScan()
{
	APlayerController* RequestingPlayer = ActiveRequestingPlayer;
	const TArray<FTerScanResult> CompletedResults = RevealedResults;
	bTargetsCompleted = true;
	OnScanCompleted.Broadcast(RequestingPlayer, CompletedResults);
}

void UTerScanComponent::CancelScan()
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
