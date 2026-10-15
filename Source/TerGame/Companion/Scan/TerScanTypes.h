#pragma once

#include "CoreMinimal.h"
#include "TerScanTypes.generated.h"

class AActor;
class UTerScannableComponent;

UENUM(BlueprintType)
enum class ETerScanFaceDisplay : uint8
{
	None,
	EyesOverlay UMETA(DisplayName="Eyes + Digital Overlay"),
	AnalysisScreen UMETA(DisplayName="Full Face Analysis"),
	HologramPanel UMETA(DisplayName="Floating Hologram Panel")
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerScannableInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scan")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scan", meta=(MultiLine="true"))
	FText Description;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerScanResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Scan")
	TObjectPtr<AActor> TargetActor;

	UPROPERTY(BlueprintReadOnly, Category="Scan")
	TObjectPtr<UTerScannableComponent> ScannableComponent;

	UPROPERTY(BlueprintReadOnly, Category="Scan")
	FTerScannableInfo Info;

	UPROPERTY(BlueprintReadOnly, Category="Scan")
	FVector WorldLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Scan")
	float Distance = 0.0f;
};
