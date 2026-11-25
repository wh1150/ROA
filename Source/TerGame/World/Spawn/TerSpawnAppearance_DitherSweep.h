#pragma once

#include "World/Spawn/TerSpawnAppearanceDefinition.h"
#include "TerSpawnAppearance_DitherSweep.generated.h"

class UMaterialInterface;

UCLASS()
class TERGAME_API UTerSpawnAppearance_DitherSweep : public UTerSpawnAppearanceDefinition
{
	GENERATED_BODY()

public:
	virtual bool StartAppearance(APawn* Enemy, FSimpleDelegate OnFinished) const override;

	UPROPERTY(EditAnywhere, Category="Appearance")
	TObjectPtr<UMaterialInterface> Material;

	UPROPERTY(EditAnywhere, Category="Appearance", meta=(ClampMin="0.01"))
	float Speed = 1000.0f;

	UPROPERTY(EditAnywhere, Category="Appearance", meta=(ClampMin="0.01"))
	float Band = 100.0f;

	UPROPERTY(EditAnywhere, Category="Appearance")
	FVector OriginOffset = FVector::ZeroVector;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
