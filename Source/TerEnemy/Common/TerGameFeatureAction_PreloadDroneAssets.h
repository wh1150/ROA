#pragma once

#include "GameModes/TerGameFeatureAction_PreloadEnemyClasses.h"
#include "TerGameFeatureAction_PreloadDroneAssets.generated.h"

class UTexture2D;

/** Loads drone BP classes, then prepares their authored effects before Experience readiness. */
UCLASS(DisplayName="Preload Drone Assets", EditInlineNew)
class TERENEMY_API UTerGameFeatureAction_PreloadDroneAssets final : public UTerGameFeatureAction_PreloadEnemyClasses
{
	GENERATED_BODY()

public:
	virtual void OnGameFeatureActivatingAsync(FGameFeatureActivatingContext& Context, FSimpleDelegate OnComplete) override;
	virtual void OnGameFeatureDeactivating(FGameFeatureDeactivatingContext& Context) override;
	virtual void CollectNiagaraWarmupSystems(TArray<UNiagaraSystem*>& OutSystems) const override;
	virtual void CollectRenderWarmup(AActor* Owner, TArray<TObjectPtr<UPrimitiveComponent>>& OutComponents,
		TArray<TObjectPtr<UMaterialInterface>>& OutMaterials) const override;

private:
	/** 시체 디졸브에서만 쓰는 텍스처. 숨긴 워밍업 메시로는 스트리밍되지 않아 경험이 켜져 있는 동안 전체 밉을 상주시킨다. */
	UPROPERTY(Transient)
	mutable TArray<TObjectPtr<UTexture2D>> ResidentDissolveTextures;
};
