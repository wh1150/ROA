#pragma once

#include "GameFramework/Actor.h"

#include "TerScanPathActor.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class USplineComponent;
class USplineMeshComponent;
class UStaticMesh;

// --- 스캔으로 잠시 드러나는 길 안내 띠. 스플라인 점 순서(0 → N)가 진행 방향이다.
UCLASS()
class TERGAME_API ATerScanPathActor : public AActor
{
	GENERATED_BODY()

public:
	ATerScanPathActor();

	// --- 스캔 구와 겹칠 때만 표시를 시작한다. 표시 중 다시 호출되면 새 스캔 기준으로 다시 시작한다.
	void BeginScanReveal(const FVector& ScanOrigin, float ScanRadius, float WaveSpeed);

	UMaterialInterface* GetPathMaterial() const { return PathMaterial; }

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|ScanPath")
	TObjectPtr<USplineComponent> Spline;

	// --- X축(길이)·Y축(폭)으로 놓인 띠 메시. 길이 방향으로 잘게 나뉘어 있어야 곡선을 따라 휜다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|ScanPath")
	TObjectPtr<UStaticMesh> PathMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|ScanPath")
	TObjectPtr<UMaterialInterface> PathMaterial;

	// --- 구간 하나의 목표 길이. 전체 길이를 이 값에 가장 가까운 같은 길이로 나눈다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|ScanPath", meta=(ClampMin="10.0", Units="cm"))
	float SegmentLength = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|ScanPath", meta=(ClampMin="1.0", Units="cm"))
	float PathWidth = 80.0f;

	// --- 스플라인 위쪽으로 띄우는 거리. 바닥과의 Z-파이팅 방지용.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|ScanPath", meta=(ClampMin="0.0", Units="cm"))
	float SurfaceOffset = 2.0f;

	// --- 파동이 닿은 지점이 등장 커브(CRV_ScanPathAppear)를 끝까지 재생하는 시간.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|ScanPath", meta=(ClampMin="0.01", Units="s"))
	float AppearDuration = 0.3f;

	// --- 스캔 시작 후 퇴장 파동이 원점에서 출발하는 시각. 등장과 같은 속도로 퍼진다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|ScanPath", meta=(ClampMin="0.0", Units="s"))
	float ExitStartTime = 6.0f;

	// --- 퇴장 파동이 닿은 지점이 퇴장 커브(CRV_ScanPathExit)를 끝까지 재생하는 시간.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|ScanPath", meta=(ClampMin="0.01", Units="s"))
	float ExitDuration = 0.5f;

private:
	void BuildSegments();
	void HidePath();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PathMaterialInstance;

	FTimerHandle HideTimer;
};
