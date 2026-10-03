#pragma once

#include "Engine/DataAsset.h"
#include "Engine/EngineTypes.h"
#include "TerAttackTraceData.generated.h"

UCLASS(BlueprintType)
class TERGAME_API UTerAttackTraceData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Trace")
	FName BaseSocket = TEXT("Blade_Base");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Trace")
	FName TipSocket = TEXT("Blade_Tip");

	// Includes both endpoints.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Trace", meta=(ClampMin="2"))
	int32 SampleCount = 5;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Trace", meta=(ClampMin="0.1", Units="cm"))
	float TraceRadius = 5.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Trace")
	TEnumAsByte<ECollisionChannel> TraceChannel = ECC_Visibility;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
