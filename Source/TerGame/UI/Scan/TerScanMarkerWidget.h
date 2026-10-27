#pragma once

#include "Blueprint/UserWidget.h"
#include "TerScanMarkerWidget.generated.h"

class UTerScannableComponent;
class UMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UCameraComponent;
class UFont;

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
};

/** Local-player-only scan points, distances and off-screen directions. No lock-on information. */
UCLASS()
class TERGAME_API UTerScanMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UTerScanMarkerWidget(const FObjectInitializer& ObjectInitializer);
	void RevealTarget(UTerScannableComponent* Target, float Duration);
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

private:
	void DestroyOutline(FTerScanMarkerEntry& Entry);
	struct FOutlineStyleState
	{
		float Remaining = 0.0f;
		float LastOpacity = -1.0f;
	};
	// Non-owning keys: the last marker releases its style before releasing the MID reference.
	TMap<UMaterialInstanceDynamic*, FOutlineStyleState> OutlineStyles;
	UPROPERTY(Transient)
	TArray<FTerScanMarkerEntry> Markers;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Scan|Presentation", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UMaterialInterface> OutlineMaterial;
	UPROPERTY(EditDefaultsOnly, Category = "Scan|Presentation")
	TObjectPtr<UFont> MarkerFont;
	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> OutlineCamera;
	float PreviousBlendWeight = 0.0f;
	bool bOutlineAttached = false;
};
