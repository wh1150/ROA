#pragma once

#include "GameModes/TerGameFeatureAction_PreloadEnemyClasses.h"
#include "TerGameFeatureAction_PreloadDroneAssets.generated.h"

/** Loads drone BP classes, then prepares their authored effects before Experience readiness. */
UCLASS(DisplayName="Preload Drone Assets", EditInlineNew)
class TERENEMY_API UTerGameFeatureAction_PreloadDroneAssets final : public UTerGameFeatureAction_PreloadEnemyClasses
{
	GENERATED_BODY()

public:
	virtual void OnGameFeatureActivatingAsync(FGameFeatureActivatingContext& Context, FSimpleDelegate OnComplete) override;
	virtual void CollectNiagaraWarmupSystems(TArray<UNiagaraSystem*>& OutSystems) const override;
	virtual void CollectRenderWarmup(AActor* Owner, TArray<TObjectPtr<UPrimitiveComponent>>& OutComponents,
		TArray<TObjectPtr<UMaterialInterface>>& OutMaterials) const override;
};
