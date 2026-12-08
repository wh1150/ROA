#pragma once

#include "Components/ActorComponent.h"
#include "Suget/Scan/TerScanTypes.h"

#include "TerScannableComponent.generated.h"

// --- Marks an actor as a local scan target and provides the information shown to the scanning player.
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerScannableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerScannableComponent();

	UFUNCTION(BlueprintPure, Category="Ter|Scan")
	FTerScannableInfo GetScannableInfo() const { return ScannableInfo; }

	UFUNCTION(BlueprintPure, Category="Ter|Scan")
	FVector GetScanWorldLocation() const;

	void SetScannableInfo(const FText& DisplayName, const FText& Description);
	FVector GetMarkerWorldLocation() const;
	FLinearColor GetMarkerColor() const { return MarkerColor; }
	void SetMarkerColor(const FLinearColor& Color) { MarkerColor = Color; }
	FLinearColor GetOutlineColor() const { return OutlineColor; }
	void SetOutlineColor(const FLinearColor& Color);
	float GetOutlineThickness() const { return OutlineThickness; }
	// --- Off while the owner is dead or pooled; the scan skips it and drops any shown marker.
	bool IsScanEnabled() const { return bScanEnabled; }
	void SetScanEnabled(bool bEnabled) { bScanEnabled = bEnabled; }
	float GetMaxScanDistance() const { return MaxScanDistance; }
	void SetMaxScanDistance(float Distance) { MaxScanDistance = FMath::Max(Distance, 0.0f); }

protected:
	bool bScanEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan")
	FTerScannableInfo ScannableInfo;

	// --- Farthest distance at which a scan finds this target. Zero uses the scanner's full radius.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan", meta=(ClampMin="0.0", Units="cm"))
	float MaxScanDistance = 0.0f;

	// --- Local offset from the owning actor used for the scan marker.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan")
	FVector MarkerOffset = FVector::ZeroVector;

	// --- HUD point color, independent of the outline.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan")
	FLinearColor MarkerColor = FLinearColor(1.0f, 0.75f, 0.05f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Outline")
	FLinearColor OutlineColor = FLinearColor(0.25f, 0.8f, 1.0f, 0.5);

	// --- Screen-space sampling width in pixels, independent of target distance. Zero hides the outline.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Scan|Outline", meta=(ClampMin="0.0", UIMax="8.0"))
	float OutlineThickness = 0.75f;
};
