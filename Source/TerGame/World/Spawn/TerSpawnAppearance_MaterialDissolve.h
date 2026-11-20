#pragma once

#include "World/Spawn/TerSpawnAppearanceDefinition.h"
#include "TerSpawnAppearance_MaterialDissolve.generated.h"

class UMaterialInterface;

UCLASS()
class TERGAME_API UTerSpawnAppearance_MaterialDissolve : public UTerSpawnAppearanceDefinition
{
	GENERATED_BODY()

public:
	virtual bool StartAppearance(APawn* Enemy, FSimpleDelegate OnFinished) const override;

	UPROPERTY(EditAnywhere, Category="Appearance")
	TObjectPtr<UMaterialInterface> Material;

	UPROPERTY(EditAnywhere, Category="Appearance", meta=(ClampMin="0.01", Units="s"))
	float Duration = 1.0f;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
