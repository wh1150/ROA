#pragma once

#include "Components/ActorComponent.h"
#include "Suget/Scan/TerScanTypes.h"
#include "Curves/CurveFloat.h"

#include "TerScanComponent.generated.h"

class APawn;
class APlayerController;
class UCameraComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTerScanMarkerWidget;
struct FHitResult;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerScanCompletedSignature, APlayerController*, RequestingPlayer,
	const TArray<FTerScanResult>&, Results);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerScanTargetRevealedSignature, APlayerController*, RequestingPlayer,
	const FTerScanResult&, Result);

/** Performs a single local scan pulse around its owning companion. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerScanComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerScanComponent();

	/** Prepare the same mesh/material combinations as the pulse, without displaying a scan. */
	void CollectRenderWarmup(AActor* WarmupOwner, TArray<TObjectPtr<UStaticMeshComponent>>& OutComponents,
		TArray<TObjectPtr<UMaterialInterface>>& OutMaterials) const;

	/** Starts one local scan pulse. Returns false when scanning is unavailable or already in progress. */
	UFUNCTION(BlueprintCallable, Category="Ter|Scan")
	bool PulseScan(APlayerController* RequestingPlayer);

	UFUNCTION(BlueprintPure, Category="Ter|Scan")
	bool IsScanActive() const { return bScanActive; }

	/** Broadcast once for each target when the expanding wave reaches it. */
	UPROPERTY(BlueprintAssignable, Category="Ter|Scan")
	FTerScanTargetRevealedSignature OnScanTargetRevealed;

	/** Broadcast after the wave reaches the detection radius; the visual wave may continue. */
	UPROPERTY(BlueprintAssignable, Category="Ter|Scan")
	FTerScanCompletedSignature OnScanCompleted;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan", meta=(ClampMin="0.0", Units="cm"))
	float ScanRadius = 10000.0f;

	/** Maximum visual radius, independent of target detection. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="1.0", Units="cm"))
	float ScanVisualRadius = 20000.0f;

	/** Visual strength falls smoothly from this radius to ScanVisualRadius. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="0.0", Units="cm"))
	float ScanVisualFadeStartRadius = 10000.0f;

	/** Time for the wave to reach ScanVisualRadius, including the outer fading region. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan", meta=(ClampMin="0.1", Units="s"))
	float ScanDuration = 2.0f;

	/** Post-process parameters include ScanVisualRadius and ScanVisualFadeStartRadius, independent of ScanRadius. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual")
	TObjectPtr<UMaterialInterface> ScanSurfaceMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Scan|UI")
	TSubclassOf<UTerScanMarkerWidget> MarkerWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="0.1", Units="s"))
	float ScanAfterglowDuration = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual")
	TObjectPtr<UMaterialInterface> ScanOrbitMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="1.0", Units="cm"))
	float ScanOrbitRadius = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="0.1", Units="cm"))
	float ScanOrbitHeight = 8.0f;

	/** Inline-editable curve: X is seconds since scan start; Y is diameter scale (0 = zero, 1 = normal). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Scan|Visual|Orbit")
	FRuntimeFloatCurve ScanOrbitGrowCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Ambient")
	TObjectPtr<UMaterialInterface> ScanAmbientMaterial;

	/** X: seconds since display arrival. Y: rise progress (0 = 18 cm below, 1 = resting height). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Scan|Visual|Ambient")
	FRuntimeFloatCurve ScanDisplayRiseCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Ambient", meta=(ClampMin="1.0", Units="cm"))
	float ScanFloorBandRadius = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="0.1", Units="s"))
	float ScanMarkerDuration = 6.0f;

	/** Select one of the three scan displays; the normal face returns when the pulse ends. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Scan|Visual|Face")
	ETerScanFaceDisplay ScanFaceDisplay = ETerScanFaceDisplay::EyesOverlay;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Face")
	TObjectPtr<UMaterialInterface> ScanFacePanelMaterial;

	/** Panel center in visor-local centimeters. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Face")
	FVector ScanFacePanelOffset = FVector(0.0f, 18.0f, 0.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Face", meta=(ClampMin="1.0", Units="cm"))
	FVector2D ScanFacePanelSize = FVector2D(32.0f, 20.0f);

private:
	UPROPERTY(Transient)
	TObjectPtr<UTerScanMarkerWidget> MarkerWidget;

	TArray<FTerScanResult> GatherScanResults(APlayerController* RequestingPlayer) const;
	void CreateWaveVisualization();
	void UpdateWaveVisualization();
	void CreateAmbientVisualization();
	void UpdateAmbientVisualization(float DeltaTime = 0.0f);
	void UpdateMaterialClock(float DeltaTime);
	void CreateFaceVisualization();
	void UpdateFaceVisualization();
	void ClearFaceVisualization();
	bool FindAmbientFloor(const FVector& Location, FHitResult& Hit) const;
	float GetOrbitGrowthScale() const;
	void RevealReachedTargets(float CurrentRadius);
	void FinishScan();
	void CancelScan();
	UStaticMeshComponent* AcquireVisualization(TArray<TObjectPtr<UStaticMeshComponent>>& Pool,
		int32 Index, AActor* ComponentOwner, UStaticMesh* MeshAsset, UMaterialInterface* MaterialParent);
	static void ReturnVisualization(UStaticMeshComponent* Mesh);
	void ReleaseVisualizationPool();

	// Strong component references retain their assigned MIDs between pulses; active arrays only track live effects.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PooledOrbitMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PooledAmbientMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PooledFacePanels;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PooledScanMaterial;

	TWeakObjectPtr<APawn> VisualizationPawn;

	UPROPERTY(Transient)
	TObjectPtr<APlayerController> ActiveRequestingPlayer;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ActiveScanMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> ActiveScanCamera;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ActiveFaceMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ActiveFacePanel;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMesh> OrbitBandMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ActiveOrbitMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ActiveOrbitMaterials;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Scan|Visual|Face", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMesh> HologramPanelMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ActiveAmbientMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ActiveAmbientMaterials;

	TArray<float> AmbientArrivalTimes;
	TArray<int32> AmbientModes;
	int32 AmbientPatternIndex = 0;

	UPROPERTY(Transient)
	TArray<FTerScanResult> PendingResults;

	UPROPERTY(Transient)
	TArray<FTerScanResult> RevealedResults;

	FVector ScanOrigin = FVector::ZeroVector;
	float ScanElapsed = 0.0f;
	FLinearColor MaterialClock = FLinearColor::Black;
	bool bFaceVisualizationFinished = false;
	int32 NextResultIndex = 0;
	float PreviousPostProcessBlendWeight = 0.0f;
	bool bTargetsCompleted = false;
	bool bScanActive = false;
	TArray<TWeakObjectPtr<UMeshComponent>> ScanCharacterMeshes;
	TArray<bool> PreviousCharacterCustomDepth;
};
