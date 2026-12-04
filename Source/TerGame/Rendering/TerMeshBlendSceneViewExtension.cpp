// Copyright Epic Games, Inc. All Rights Reserved.

#include "Rendering/TerMeshBlendSceneViewExtension.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "PostProcess/PostProcessMaterialInputs.h"
#include "Rendering/TerMeshBlendWorldSubsystem.h"
#include "RenderingThread.h"
#include "SceneView.h"
#include "TerMeshBlendShader.h"

namespace TerMeshBlendCVars
{
	static TAutoConsoleVariable<int32> CVarEnable(
		TEXT("r.TerBlend.Enable"),
		1,
		TEXT("Enable/disable MeshBlend BeforeDOF Compute Shader pass."),
		ECVF_RenderThreadSafe);

	static TAutoConsoleVariable<int32> CVarQuality(
		TEXT("r.TerBlend.Quality"),
		1,
		TEXT("MeshBlend sample quality: 0=Low(6), 1=Medium(10), 2=High(16)."),
		ECVF_RenderThreadSafe);

	static TAutoConsoleVariable<float> CVarMaxScreenRadiusPx(
		TEXT("r.TerBlend.MaxScreenRadiusPx"),
		28.0f,
		TEXT("Maximum screen-space search radius in pixels for MeshBlend."),
		ECVF_RenderThreadSafe);

	static TAutoConsoleVariable<float> CVarNoiseStrength(
		TEXT("r.TerBlend.NoiseStrength"),
		0.35f,
		TEXT("Edge dither noise strength [0..1] for MeshBlend."),
		ECVF_RenderThreadSafe);

	static TAutoConsoleVariable<float> CVarSlopeAttenuation(
		TEXT("r.TerBlend.SlopeAttenuation"),
		0.75f,
		TEXT("Grazing-angle blend width attenuation [0..1]."),
		ECVF_RenderThreadSafe);

	static TAutoConsoleVariable<float> CVarDepthOcclusionScale(
		TEXT("r.TerBlend.DepthOcclusionScale"),
		0.002f,
		TEXT("Relative depth tolerance between SceneDepth and CustomDepth."),
		ECVF_RenderThreadSafe);

	static TAutoConsoleVariable<int32> CVarTemporalDither(
		TEXT("r.TerBlend.TemporalDither"),
		1,
		TEXT("Enable per-frame IGN dither jitter (recommended with TSR/TAA)."),
		ECVF_RenderThreadSafe);

	static TAutoConsoleVariable<int32> CVarDebugView(
		TEXT("r.TerBlend.DebugView"),
		0,
		TEXT("MeshBlend debug visualization: 0=Off, 1=ID Colors, 2=Size Tiers, 3=Weight Heatmap, 4=Volume Mask."),
		ECVF_RenderThreadSafe);

	static TAutoConsoleVariable<int32> CVarIgnoreVolumes(
		TEXT("r.TerBlend.IgnoreVolumes"),
		0,
		TEXT("Bypass ATerMeshBlendVolume culling for debugging (0=Volume-gated, 1=All MeshBlend stencils)."),
		ECVF_RenderThreadSafe);
}

FTerMeshBlendSceneViewExtension::FTerMeshBlendSceneViewExtension(const FAutoRegister& AutoReg, UWorld* InWorld)
	: FWorldSceneViewExtension(AutoReg, InWorld)
{
}

bool FTerMeshBlendSceneViewExtension::IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const
{
	if (TerMeshBlendCVars::CVarEnable.GetValueOnAnyThread() == 0)
	{
		return false;
	}
	return FWorldSceneViewExtension::IsActiveThisFrame_Internal(Context);
}

void FTerMeshBlendSceneViewExtension::SetupViewFamily(FSceneViewFamily& InViewFamily)
{
	TArray<FTerMeshBlendVolumeSnapshot> Collected;
	if (UWorld* OwnerWorld = GetWorld())
	{
		if (const UTerMeshBlendWorldSubsystem* Subsystem = OwnerWorld->GetSubsystem<UTerMeshBlendWorldSubsystem>())
		{
			Collected = Subsystem->GatherActiveVolumeSnapshots();
		}
	}

	FScopeLock Lock(&SnapshotsLock);
	FrameSnapshots = MoveTemp(Collected);
}

void FTerMeshBlendSceneViewExtension::SubscribeToPostProcessingPass(
	EPostProcessingPass Pass,
	const FSceneView& InView,
	FPostProcessingPassDelegateArray& InOutPassCallbacks,
	bool bIsPassEnabled)
{
	if (Pass == EPostProcessingPass::BeforeDOF)
	{
		InOutPassCallbacks.Add(FPostProcessingPassDelegate::CreateSP(
			this, &FTerMeshBlendSceneViewExtension::RenderMeshBlend_RenderThread));
	}
}

FScreenPassTexture FTerMeshBlendSceneViewExtension::RenderMeshBlend_RenderThread(
	FRDGBuilder& GraphBuilder,
	const FSceneView& View,
	const FPostProcessMaterialInputs& Inputs)
{
	if (TerMeshBlendCVars::CVarEnable.GetValueOnRenderThread() == 0)
	{
		return Inputs.ReturnUntouchedSceneColorForPostProcessing(GraphBuilder);
	}

	TArray<FTerMeshBlendVolumeSnapshot> LocalSnapshots;
	{
		FScopeLock Lock(&SnapshotsLock);
		LocalSnapshots = FrameSnapshots;
	}

	const bool bIgnoreVolumes = TerMeshBlendCVars::CVarIgnoreVolumes.GetValueOnRenderThread() != 0;
	const uint32 DebugView = static_cast<uint32>(FMath::Clamp(TerMeshBlendCVars::CVarDebugView.GetValueOnRenderThread(), 0, 4));

	if (!bIgnoreVolumes && LocalSnapshots.IsEmpty() && DebugView != 4)
	{
		return Inputs.ReturnUntouchedSceneColorForPostProcessing(GraphBuilder);
	}

	FTerMeshBlendPassParams PassParams;
	PassParams.bIgnoreVolumes = bIgnoreVolumes ? 1u : 0u;
	PassParams.DebugView = DebugView;

	const FIntRect ViewRect = Inputs.GetInput(EPostProcessMaterialInput::SceneColor).ViewRect;
	FIntRect CombinedRect(INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN);
	bool bAnyCornerInsideCamera = false;

	const FVector PreViewTranslation = View.ViewMatrices.GetPreViewTranslation();
	const FMatrix InvTranslation = FTranslationMatrix(-PreViewTranslation);
	const FMatrix& ViewProjMatrix = View.ViewMatrices.GetWorldToClip();
	const FVector CameraWorldPos = View.ViewMatrices.GetViewOrigin();

	for (const FTerMeshBlendVolumeSnapshot& Snapshot : LocalSnapshots)
	{
		if (PassParams.VolumeCount >= FTerMeshBlendPassParams::MaxVolumes)
		{
			break;
		}
		if (!Snapshot.WorldBounds.IsValid)
		{
			continue;
		}
		const FVector Center = Snapshot.WorldBounds.GetCenter();
		const FVector Extent = Snapshot.WorldBounds.GetExtent();
		if (!View.ViewFrustum.IntersectBox(Center, Extent))
		{
			continue;
		}

		const uint32 Slot = PassParams.VolumeCount++;
		const FMatrix WorldToLocalD(Snapshot.WorldToLocal);
		PassParams.VolumeTranslatedWorldToLocal[Slot] = FMatrix44f(InvTranslation * WorldToLocalD);
		PassParams.VolumeExtentAndFade[Slot] = FVector4f(
			Snapshot.HalfExtent.X,
			Snapshot.HalfExtent.Y,
			Snapshot.HalfExtent.Z,
			Snapshot.FadeDistance);

		if (Snapshot.WorldBounds.IsInsideOrOn(CameraWorldPos))
		{
			bAnyCornerInsideCamera = true;
		}
		else if (!bAnyCornerInsideCamera)
		{
			FVector Corners[8];
			Snapshot.WorldBounds.GetVertices(Corners);
			for (const FVector& Corner : Corners)
			{
				FVector2D ScreenPos;
				if (FSceneView::ProjectWorldToScreen(Corner, ViewRect, ViewProjMatrix, ScreenPos, true))
				{
					CombinedRect.Min.X = FMath::Min(CombinedRect.Min.X, FMath::FloorToInt(ScreenPos.X));
					CombinedRect.Min.Y = FMath::Min(CombinedRect.Min.Y, FMath::FloorToInt(ScreenPos.Y));
					CombinedRect.Max.X = FMath::Max(CombinedRect.Max.X, FMath::CeilToInt(ScreenPos.X));
					CombinedRect.Max.Y = FMath::Max(CombinedRect.Max.Y, FMath::CeilToInt(ScreenPos.Y));
				}
				else
				{
					bAnyCornerInsideCamera = true;
					break;
				}
			}
		}
	}

	if (!bIgnoreVolumes && PassParams.VolumeCount == 0 && DebugView != 4)
	{
		return Inputs.ReturnUntouchedSceneColorForPostProcessing(GraphBuilder);
	}

	if (bIgnoreVolumes || bAnyCornerInsideCamera || DebugView == 4 || CombinedRect.Min.X > CombinedRect.Max.X)
	{
		PassParams.ActiveScreenRect = ViewRect;
	}
	else
	{
		const int32 PadPx = FMath::CeilToInt(FMath::Max(1.0f, TerMeshBlendCVars::CVarMaxScreenRadiusPx.GetValueOnRenderThread())) + 2;
		CombinedRect.Min -= FIntPoint(PadPx, PadPx);
		CombinedRect.Max += FIntPoint(PadPx, PadPx);
		CombinedRect.Clip(ViewRect);
		PassParams.ActiveScreenRect = CombinedRect;
	}

	const int32 Quality = FMath::Clamp(TerMeshBlendCVars::CVarQuality.GetValueOnRenderThread(), 0, 2);
	PassParams.SampleCount = (Quality == 0) ? 6 : (Quality == 1 ? 10 : 16);
	PassParams.MaxScreenRadiusPx = FMath::Max(1.0f, TerMeshBlendCVars::CVarMaxScreenRadiusPx.GetValueOnRenderThread());
	PassParams.NoiseStrength = FMath::Clamp(TerMeshBlendCVars::CVarNoiseStrength.GetValueOnRenderThread(), 0.0f, 1.0f);
	PassParams.SlopeAttenuation = FMath::Clamp(TerMeshBlendCVars::CVarSlopeAttenuation.GetValueOnRenderThread(), 0.0f, 1.0f);
	PassParams.DepthOcclusionScale = FMath::Max(0.0001f, TerMeshBlendCVars::CVarDepthOcclusionScale.GetValueOnRenderThread());
	PassParams.bTemporalDither = (TerMeshBlendCVars::CVarTemporalDither.GetValueOnRenderThread() != 0) ? 1u : 0u;

	return AddTerMeshBlendPass(GraphBuilder, View, Inputs, PassParams);
}
