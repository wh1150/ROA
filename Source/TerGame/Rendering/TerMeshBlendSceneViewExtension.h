// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Rendering/TerMeshBlendWorldSubsystem.h"
#include "SceneViewExtension.h"

/**
 * Injects the TerMeshBlend Compute Shader pass at BeforeDOF (after lighting, before DOF/upscaling).
 * Skips GPU dispatch completely when no active ATerMeshBlendVolume intersects the camera frustum.
 */
class FTerMeshBlendSceneViewExtension final : public FWorldSceneViewExtension
{
public:
	FTerMeshBlendSceneViewExtension(const FAutoRegister& AutoReg, UWorld* InWorld);

	virtual void SetupViewFamily(FSceneViewFamily& InViewFamily) override;
	virtual void SubscribeToPostProcessingPass(
		EPostProcessingPass Pass,
		const FSceneView& InView,
		FPostProcessingPassDelegateArray& InOutPassCallbacks,
		bool bIsPassEnabled) override;

protected:
	virtual bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override;

private:
	FScreenPassTexture RenderMeshBlend_RenderThread(
		FRDGBuilder& GraphBuilder,
		const FSceneView& View,
		const FPostProcessMaterialInputs& Inputs);

	FCriticalSection SnapshotsLock;
	TArray<FTerMeshBlendVolumeSnapshot> FrameSnapshots;
};
