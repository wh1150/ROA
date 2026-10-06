#pragma once

#include "Components/ActorComponent.h"
#include "Companion/Scan/TerScanTypes.h"

#include "TerScanComponent.generated.h"

class APlayerController;
class UCameraComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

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
	float ScanDuration = 5.333333f;

	/** Post-process parameters include ScanVisualRadius and ScanVisualFadeStartRadius, independent of ScanRadius. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual")
	TObjectPtr<UMaterialInterface> ScanSurfaceMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="0.1", Units="s"))
	float ScanAfterglowDuration = 1.65f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual")
	TObjectPtr<UMaterialInterface> ScanOrbitMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="1.0", Units="cm"))
	float ScanOrbitRadius = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="0.1", Units="cm"))
	float ScanOrbitHeight = 8.0f;

	/** Temporary target markers for verifying reveals before a scan HUD is connected. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Debug")
	bool bShowDebugVisualization = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Debug", meta=(ClampMin="0.0", Units="s"))
	float DebugVisualizationDuration = 2.0f;

private:
	TArray<FTerScanResult> GatherScanResults(APlayerController* RequestingPlayer) const;
	void CreateWaveVisualization();
	void UpdateWaveVisualization();
	void RevealReachedTargets(float CurrentRadius);
	void FinishScan();
	void CancelScan();

	UPROPERTY(Transient)
	TObjectPtr<APlayerController> ActiveRequestingPlayer;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ActiveScanMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> ActiveScanCamera;

	UPROPERTY()
	TObjectPtr<UStaticMesh> OrbitBandMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ActiveOrbitMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ActiveOrbitMaterial;

	UPROPERTY(Transient)
	TArray<FTerScanResult> PendingResults;

	UPROPERTY(Transient)
	TArray<FTerScanResult> RevealedResults;

	FVector ScanOrigin = FVector::ZeroVector;
	float ScanElapsed = 0.0f;
	int32 NextResultIndex = 0;
	float PreviousPostProcessBlendWeight = 0.0f;
	bool bTargetsCompleted = false;
	bool bScanActive = false;
	TArray<TWeakObjectPtr<UMeshComponent>> ScanCharacterMeshes;
	TArray<bool> PreviousCharacterCustomDepth;
};
