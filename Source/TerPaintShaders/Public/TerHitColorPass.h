#pragma once

#include "CoreMinimal.h"
#include "PrimitiveComponentId.h"
#include "SceneViewExtension.h"

class UTextureRenderTarget2D;

// Main-depth pass for the hit profile's selected color layers.
class TERPAINTSHADERS_API FTerHitColorPass : public FWorldSceneViewExtension
{
public:
	FTerHitColorPass(const FAutoRegister& AutoRegister, UWorld* World);
	void Update(const TArray<FPrimitiveComponentId>& Components, UTextureRenderTarget2D* Target);
	virtual void SetupViewFamily(FSceneViewFamily&) override {}
	virtual void SetupView(FSceneViewFamily&, FSceneView&) override {}
	virtual void BeginRenderViewFamily(FSceneViewFamily&) override {}
	virtual void PrePostProcessPass_RenderThread(FRDGBuilder&, const FSceneView&, const FPostProcessingInputs&) override;
private:
	FCriticalSection Lock;
	TArray<FPrimitiveComponentId> Selected;
	FTextureRHIRef Output;
};
