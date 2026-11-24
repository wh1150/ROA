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

// --- Performs a single local scan pulse around its owning companion.
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerScanComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerScanComponent();

	// --- 로컬 플레이어의 스캔 시작. 이미 진행 중이거나 사용할 수 없으면 false를 반환한다.
	UFUNCTION(BlueprintCallable, Category="Ter|Scan")
	bool PulseScan(APlayerController* RequestingPlayer);
	/** Local machinery interaction: orbit bands only, without a world scan or target reveals. */
	void BeginExecutionOrbit(APlayerController* Player);
	void EndExecutionOrbit();

	UFUNCTION(BlueprintPure, Category="Ter|Scan")
	bool IsScanActive() const { return bScanActive; }

	// --- Broadcast once for each target when the expanding wave reaches it.
	UPROPERTY(BlueprintAssignable, Category="Ter|Scan")
	FTerScanTargetRevealedSignature OnScanTargetRevealed;

	// --- Broadcast after the wave reaches the detection radius; the visual wave may continue.
	UPROPERTY(BlueprintAssignable, Category="Ter|Scan")
	FTerScanCompletedSignature OnScanCompleted;

	// --- 실제 스캔과 동일한 메시·머테리얼 조합을 표시 없이 워밍업 목록에 추가한다.
	void CollectRenderWarmup(AActor* WarmupOwner, TArray<TObjectPtr<UStaticMeshComponent>>& OutComponents,
		TArray<TObjectPtr<UMaterialInterface>>& OutMaterials) const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan", meta=(ClampMin="0.0", Units="cm"))
	float ScanRadius = 10000.0f;

	// --- Maximum visual radius, independent of target detection.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="1.0", Units="cm"))
	float ScanVisualRadius = 20000.0f;

	// --- Visual strength falls smoothly from this radius to ScanVisualRadius.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="0.0", Units="cm"))
	float ScanVisualFadeStartRadius = 10000.0f;

	// --- Time for the wave to reach ScanVisualRadius, including the outer fading region.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan", meta=(ClampMin="0.1", Units="s"))
	float ScanDuration = 2.0f;

	// --- Post-process parameters include ScanVisualRadius and ScanVisualFadeStartRadius, independent of ScanRadius.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual")
	TObjectPtr<UMaterialInterface> ScanSurfaceMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Scan|UI")
	TSubclassOf<UTerScanMarkerWidget> MarkerWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="0.1", Units="s"))
	float ScanAfterglowDuration = 2.0f;

	// --- 스캔 시작 후 스겟 링이 종료 점멸을 시작하는 시각(초).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Exit|Suget", meta=(ClampMin="0", Units="s"))
	float SugetBlinkStartDelay = 1.4f;

	// --- 스겟 링의 종료 점멸 기간(초). 짧을수록 빠르게 사라진다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Exit|Suget", meta=(ClampMin="0.01", Units="s"))
	float SugetBlinkDuration = 0.24f;

	// --- 스겟 링의 종료 점멸 횟수.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Exit|Suget", meta=(ClampMin="1"))
	int32 SugetBlinkCount = 3;

	// --- 플레이어 링 생성 후 점·커튼이 종료 점멸을 시작하는 시각(초).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Exit|Player", meta=(ClampMin="0", Units="s"))
	float PlayerDotsBlinkStartDelay = 1.2f;

	// --- 플레이어 링 생성 후 테두리 라인이 종료 점멸을 시작하는 시각(초).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Exit|Player", meta=(ClampMin="0", Units="s"))
	float PlayerLinesBlinkStartDelay = 1.65f;

	// --- 플레이어 링의 점·테두리 각각에 적용하는 종료 점멸 기간(초).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Exit|Player", meta=(ClampMin="0.01", Units="s"))
	float PlayerBlinkDuration = 0.24f;

	// --- 플레이어 링의 종료 점멸 횟수.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Exit|Player", meta=(ClampMin="1"))
	int32 PlayerBlinkCount = 3;

	// --- 오브젝트 아웃라인·거리 표시의 마지막 점멸 기간(초). 표시 수명 내에서 적용한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Exit|Object", meta=(ClampMin="0.01", Units="s"))
	float ScanExitBlinkDuration = 0.24f;

	// --- 오브젝트 아웃라인·거리 표시의 종료 점멸 횟수.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Exit|Object", meta=(ClampMin="1"))
	int32 ScanExitBlinkCount = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual")
	TObjectPtr<UMaterialInterface> ScanOrbitMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="1.0", Units="cm"))
	float ScanOrbitRadius = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="0.1", Units="cm"))
	float ScanOrbitHeight = 8.0f;

	// --- 스겟과 주변 띠에 사용할 메시. BP에서 지정한 에셋을 재사용한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Scan|Visual")
	TObjectPtr<UStaticMesh> OrbitBandMesh;

	// --- Inline-editable curve: X is seconds since scan start; Y is diameter scale (0 = zero, 1 = normal).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Scan|Visual|Orbit")
	FRuntimeFloatCurve ScanOrbitGrowCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Ambient")
	TObjectPtr<UMaterialInterface> ScanAmbientMaterial;

	// --- X: seconds since display arrival. Y: rise progress (0 = 18 cm below, 1 = resting height).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Scan|Visual|Ambient")
	FRuntimeFloatCurve ScanDisplayRiseCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Ambient", meta=(ClampMin="1.0", Units="cm"))
	float ScanFloorBandRadius = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual", meta=(ClampMin="0.1", Units="s"))
	float ScanMarkerDuration = 6.0f;

	// --- Select one of the three scan displays; the normal face returns when the pulse ends.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Scan|Visual|Face")
	ETerScanFaceDisplay ScanFaceDisplay = ETerScanFaceDisplay::EyesOverlay;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Face")
	TObjectPtr<UMaterialInterface> ScanFacePanelMaterial;

	// --- 공중 정보 패널과 얼굴 홀로그램에 사용할 메시.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Scan|Visual|Face")
	TObjectPtr<UStaticMesh> HologramPanelMesh;

	// --- Panel center in visor-local centimeters.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Face")
	FVector ScanFacePanelOffset = FVector(0.0f, 18.0f, 0.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Visual|Face", meta=(ClampMin="1.0", Units="cm"))
	FVector2D ScanFacePanelSize = FVector2D(32.0f, 20.0f);

private:
	bool bExecutionOrbit = false;
	friend class FTerScanLifecycleTest;
	// --- 머테리얼의 AmbientMode 값과 일치한다. 에셋 호환을 위해 숫자 순서를 유지한다.
	enum class EAmbientMode : uint8
	{
		PlayerBand,
		ProbeBand,
		ProbeBeam,
		ProbeDisplay
	};

	struct FMaterialParameters;
	static constexpr float AmbientLifetime = 2.6f;
	static constexpr int32 OrbitCount = 3;
	static constexpr int32 ProbeCount = 8;

	// --- 스캔 진행과 완료·취소. 결과는 시작 시 한 번 수집·정렬한다.
	TArray<FTerScanResult> GatherScanResults(APlayerController* RequestingPlayer) const;
	void PrepareMarkerWidget(APlayerController* RequestingPlayer);
	void RevealReachedTargets(float CurrentRadius);
	void FinishScan();
	void CancelScan();

	// --- 월드 표면과 스겟 링은 독립된 표시 수명을 사용한다.
	void CreateWaveVisualization();
	void UpdateWaveVisualization();
	void CreateOrbitVisualization();
	void UpdateOrbitVisualization();
	void CreateAmbientVisualization();
	void AddAmbientVisualization(int32 PoolIndex, EAmbientMode Mode, const FTransform& WorldTransform,
		float Arrival = 0.0f, float Seed = 0.0f);
	void UpdateAmbientVisualization(float DeltaTime = 0.0f);
	float GetPlayerBandExitTime() const;
	bool FindAmbientFloor(const FVector& Location, FHitResult& Hit) const;
	float GetOrbitGrowthScale() const;

	// --- 얼굴 표시와 공통 머테리얼 시계·점멸 설정.
	void UpdateMaterialClock(float DeltaTime);
	void SynchronizeMaterialClock(UMaterialInstanceDynamic* Material) const;
	static void ConfigureExitBlink(UMaterialInstanceDynamic* Material, int32 Count, float Duration,
		float StartTime, float SecondaryStartTime = 0.0f);
	static float GetVisualExitTime(float StartTime, float Duration);
	void CreateFaceVisualization();
	void UpdateFaceVisualization();
	void ClearFaceVisualization();

	// --- 활성 연출을 반환하면 숨김·분리하고, 오너 교체·EndPlay에서만 풀을 해제한다.
	UStaticMeshComponent* AcquireVisualization(TArray<TObjectPtr<UStaticMeshComponent>>& Pool,
		int32 Index, AActor* ComponentOwner, UStaticMesh* MeshAsset, UMaterialInterface* MaterialParent);
	static void ReturnVisualization(UStaticMeshComponent* Mesh);
	void ReleaseVisualizationPool();
	static void DestroyVisualizationMeshes(TArray<TObjectPtr<UStaticMeshComponent>>& Pool);

	UPROPERTY(Transient)
	TObjectPtr<UTerScanMarkerWidget> MarkerWidget;

	// --- 강한 참조로 메시와 MID를 보존한다. 활성 배열에는 현재 재생 중인 항목만 둔다.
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

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ActiveOrbitMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ActiveOrbitMaterials;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ActiveAmbientMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ActiveAmbientMaterials;

	TArray<float> AmbientArrivalTimes;
	TArray<EAmbientMode> AmbientModes;
	int32 AmbientPatternIndex = 0;

	UPROPERTY(Transient)
	TArray<FTerScanResult> PendingResults;

	UPROPERTY(Transient)
	TArray<FTerScanResult> RevealedResults;

	FVector ScanOrigin = FVector::ZeroVector;
	float ScanElapsed = 0.0f;
	float VisualizationEndTime = 0.0f;
	FLinearColor MaterialClock = FLinearColor::Black;
	bool bFaceVisualizationFinished = false;
	int32 NextResultIndex = 0;
	float PreviousPostProcessBlendWeight = 0.0f;
	bool bTargetsCompleted = false;
	bool bScanActive = false;
	TArray<TWeakObjectPtr<UMeshComponent>> ScanCharacterMeshes;
	TArray<bool> PreviousCharacterCustomDepth;
};
