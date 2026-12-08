#pragma once

#include "Engine/DataAsset.h"
#include "TerHitColorProfile.generated.h"

class UNiagaraSystem;
class UMaterialInterface;
class UTextureRenderTarget2D;
class UMaterialParameterCollection;

USTRUCT(BlueprintType)
struct FTerHitColorLayers
{
	GENERATED_BODY()
	// Colored, translucent renderers only; authored simulation parameters are unchanged.
	UPROPERTY(EditAnywhere) TObjectPtr<UNiagaraSystem> ColorSystem;
	// Opaque fragments and lights stay in the main scene. Empty when there are none.
	UPROPERTY(EditAnywhere) TObjectPtr<UNiagaraSystem> SceneSystem;
};

/** Optional color preservation for actual hit profiles. An empty setting keeps normal rendering. */
UCLASS(BlueprintType)
class TERGAME_API UTerHitColorProfile : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TMap<TObjectPtr<UNiagaraSystem>, FTerHitColorLayers> Systems;
	UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> CompositeMaterial;
	UPROPERTY(EditAnywhere) TObjectPtr<UTextureRenderTarget2D> DepthTarget;
	UPROPERTY(EditAnywhere) TObjectPtr<UTextureRenderTarget2D> ColorTarget;
	// CaptureActive bypasses the capture-only depth mask during normal scene rendering.
	UPROPERTY(EditAnywhere) TObjectPtr<UMaterialParameterCollection> CaptureSettings;
};
