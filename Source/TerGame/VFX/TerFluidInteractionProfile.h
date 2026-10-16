#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TerFluidInteractionProfile.generated.h"

class UStaticMesh;
class UTexture2D;
class UCurveFloat;

UENUM(BlueprintType)
enum class ETerFluidShape : uint8 { Circle, Semicircle, MeshFootprint };

UENUM(BlueprintType)
enum class ETerFluidFlow : uint8 { Radial, Forward };

/** XY fluid flow with optional hemispherical volume clearing; mesh footprints are baked in the editor. */
UCLASS(BlueprintType)
class TERGAME_API UTerFluidInteractionProfile : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shape") ETerFluidShape Shape = ETerFluidShape::Circle;
	/** Clear a ground-centered hemisphere in compatible HVOL materials; XY flow is unchanged. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shape", meta=(EditCondition="Shape == ETerFluidShape::Circle")) bool bHemisphereVolume = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shape") TObjectPtr<UStaticMesh> InteractionMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Shape") TObjectPtr<UTexture2D> MeshFootprint;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shape") FTransform LocalOffset;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shape", meta=(ClampMin="10")) float Radius = 400;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shape", meta=(ClampMin="1")) float EdgeWidth = 80;
	/** Narrow end at the fist, relative to Radius at the fixed impact point. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trail", meta=(ClampMin="0.05", ClampMax="1")) float TrailTipRadiusRatio = .45f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.05")) float ExpansionTime = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0")) float HoldTime = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing", meta=(ClampMin="0.1")) float RecoveryTime = 2.5f;
	/** Optional normalized 0..1 expansion/recovery curves; endpoints are enforced. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing") TObjectPtr<UCurveFloat> ExpansionCurve;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Timing") TObjectPtr<UCurveFloat> RecoveryCurve;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Flow") ETerFluidFlow Flow = ETerFluidFlow::Radial;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Flow", meta=(ClampMin="0")) float PushSpeed = 1000;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Flow", meta=(ClampMin="0")) float RecoverySpeed = 150;
	/** Source remains suppressed inside the contracting region, then resumes gradually. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Flow", meta=(ClampMin="0", ClampMax="1")) float SourceSuppression = 1;

	UFUNCTION(BlueprintCallable, CallInEditor, Category="Shape") bool BakeMeshFootprint();
	float SampleShape(FVector2D NormalizedPoint) const;
	bool HasValidFootprint() const { return InteractionMesh && BakedMesh == InteractionMesh && MeshFootprint && FootprintPixels.Num() == FootprintSize * FootprintSize; }
	float GetExpansion(float Alpha) const;
	float GetRecovery(float Alpha) const;
	float GetDuration() const { return FMath::Max(ExpansionTime, 0.05f) + FMath::Max(HoldTime, 0.f) + FMath::Max(RecoveryTime, 0.1f); }

private:
	static float EvaluateCurve(const UCurveFloat* Curve, float Alpha);
	UPROPERTY() TArray<uint8> FootprintPixels;
	UPROPERTY() TObjectPtr<UStaticMesh> BakedMesh;
	static constexpr int32 FootprintSize = 128;
};
