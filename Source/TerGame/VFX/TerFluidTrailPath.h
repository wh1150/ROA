#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TerFluidTrailPath.generated.h"

class UAnimMontage;
class USkeletalMesh;
class UTerFluidInteractionProfile;

USTRUCT(BlueprintType)
struct TERGAME_API FTerFluidTrailPoint
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Trail", meta=(MakeEditWidget=true)) FVector Position = FVector::ZeroVector;
	/** Seconds from the beginning of the authored montage window. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Trail", meta=(ClampMin="0")) float Time = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Trail", meta=(ClampMin="1", Units="cm")) float Radius = 100;
};

/** Baked in mesh space relative to the root at the start of the attack window. */
UCLASS(BlueprintType)
class TERGAME_API UTerFluidTrailPath : public UDataAsset
{
	GENERATED_BODY()
public:
	static constexpr int32 MaxSegments = 12;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Source") TObjectPtr<UAnimMontage> Montage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Source") TObjectPtr<USkeletalMesh> PreviewMesh;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Source") FName SocketName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Source", meta=(ClampMin="0")) float StartTime = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Source", meta=(ClampMin="0")) float EndTime = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trail") TObjectPtr<UTerFluidInteractionProfile> Profile;
	/** Ordered samples; locations and radii can be adjusted after baking. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Trail") TArray<FTerFluidTrailPoint> Points;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trail") bool bRecoverFromEnd = false;
	UFUNCTION(BlueprintPure, Category="Trail") bool IsValidPath() const;
	/** Progressive closure along the curve, with overlap between adjacent segments. */
	float GetSegmentStrength(int32 SegmentIndex, float Recovery) const;
};
