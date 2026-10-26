#pragma once

#include "UObject/Object.h"
#include "TerSwordWaveScarDefinition.generated.h"

class UMaterialInterface;
class UNiagaraSystem;

/** Data-only Blueprint defaults for a scar. No additional actor is spawned. */
UCLASS(Blueprintable, BlueprintType, meta=(DisplayName="Sword Wave Scar"))
class TERGAME_API UTerSwordWaveScarDefinition : public UObject
{
	GENERATED_BODY()

public:
	UTerSwordWaveScarDefinition();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Scar")
	TObjectPtr<UMaterialInterface> ScarMaterial;

	/** Copied Barbar presentation, emitted at the moving paint boundary. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Scar")
	TObjectPtr<UNiagaraSystem> ScarEffect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Scar", meta=(ClampMin="1.0", Units="cm"))
	float ScarWidth = 80.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Scar", meta=(ClampMin="0.01"))
	float ScarLengthScale = 10.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Scar", meta=(ClampMin="0.0", Units="s"))
	float ScarFadeDelay = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Scar", meta=(ClampMin="10.0", Units="cm"))
	float ScarSampleDistance = 40.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Scar", meta=(ClampMin="10.0", Units="cm"))
	float ScarSpawnDistance = 200.0f;
};
