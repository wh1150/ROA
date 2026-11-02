#pragma once

#include "Blueprint/UserWidget.h"
#include "TerScanMarkerWidget.generated.h"

class UTerScannableComponent;
class UMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UCameraComponent;
class UFont;
class APawn;

USTRUCT()
struct FTerScanMarkerEntry
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<UTerScannableComponent> Target;
	UPROPERTY()
	TArray<TObjectPtr<UMeshComponent>> OutlineMeshes;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> OutlineMaterial;
	FLinearColor OutlineColor = FLinearColor::White;
	float OutlineThickness = 0.0f;
	int32 OutlineStencil = 0;
	float Remaining = 0.0f;
	float ExitBlinkDuration = 0.24f;
	int32 ExitBlinkCount = 3;
	float Opacity = 1.0f;
};

/** Local-player-only scan points, distances and off-screen directions. No lock-on information. */
UCLASS()
class TERGAME_API UTerScanMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// --- 표시 수명 마지막에 아웃라인과 거리 마커를 같은 시계로 점멸한다.
	void RevealTarget(UTerScannableComponent* Target, float Duration,
		float ExitBlinkDuration = 0.24f, int32 ExitBlinkCount = 3);
	void ClearMarkers();
	bool HasMarkers() const { return !Markers.IsEmpty(); }
	UMaterialInterface* GetOutlineMaterial() const { return OutlineMaterial; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
		const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	// --- 스캔 타깃 공통 외곽선 머테리얼. 같은 스타일은 하나의 MID를 공유한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Scan|Presentation")
	TObjectPtr<UMaterialInterface> OutlineMaterial;

	// --- 거리 표시에 사용할 폰트. 비어 있으면 엔진의 기본 작은 폰트를 사용한다.
	UPROPERTY(EditDefaultsOnly, Category="Scan|Presentation")
	TObjectPtr<UFont> MarkerFont;

private:
	friend class FTerScanLifecycleTest;
	struct FMaterialParameters;
	void CreateOutline(FTerScanMarkerEntry& Entry);
	bool AcquireOutlineStyle(FTerScanMarkerEntry& Entry);
	static UMeshComponent* CreateOutlineMesh(APawn* OwnerPawn, UMeshComponent* Source, int32 Stencil);
	static void UpdateMarkerOpacity(FTerScanMarkerEntry& Entry);
	void DestroyOutline(FTerScanMarkerEntry& Entry);

	// --- 엔트리가 MID와 복제 메시의 수명을 소유한다. 종료·위젯 제거 시 함께 해제한다.
	UPROPERTY(Transient)
	TArray<FTerScanMarkerEntry> Markers;
	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> OutlineCamera;
	float PreviousBlendWeight = 0.0f;
	bool bOutlineAttached = false;
};
