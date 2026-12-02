// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerMeshBlendShader.h"

#include "DataDrivenShaderPlatformInfo.h"
#include "GlobalShader.h"
#include "PostProcess/PostProcessMaterialInputs.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "SceneRenderTargetParameters.h"
#include "SceneView.h"
#include "ShaderParameterStruct.h"

class FTerMeshBlendCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FTerMeshBlendCS);
	SHADER_USE_PARAMETER_STRUCT(FTerMeshBlendCS, FGlobalShader);

public:
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
		SHADER_PARAMETER_STRUCT_INCLUDE(FSceneTextureShaderParameters, SceneTextures)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, InputSceneColor)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutputSceneColor)
		SHADER_PARAMETER(FIntVector4, ViewRectMinSize)
		SHADER_PARAMETER(FIntVector4, ActiveRectMinMax)
		SHADER_PARAMETER(FVector4f, BlendWidthsCm)
		SHADER_PARAMETER(FVector4f, Params0)
		SHADER_PARAMETER(FVector4f, Params1)
		SHADER_PARAMETER(uint32, VolumeCount)
		SHADER_PARAMETER_ARRAY(FMatrix44f, VolumeTranslatedWorldToLocal, [FTerMeshBlendPassParams::MaxVolumes])
		SHADER_PARAMETER_ARRAY(FVector4f, VolumeExtentAndFade, [FTerMeshBlendPassParams::MaxVolumes])
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
	}
};

IMPLEMENT_GLOBAL_SHADER(FTerMeshBlendCS, "/TerPaint/Private/TerMeshBlend.usf", "MainCS", SF_Compute);

FScreenPassTexture AddTerMeshBlendPass(
	FRDGBuilder& GraphBuilder,
	const FSceneView& View,
	const FPostProcessMaterialInputs& Inputs,
	const FTerMeshBlendPassParams& Params)
{
	const FScreenPassTexture SceneColor = FScreenPassTexture::CopyFromSlice(
		GraphBuilder, Inputs.GetInput(EPostProcessMaterialInput::SceneColor));
	if (!SceneColor.IsValid() || !Inputs.SceneTextures.SceneTextures)
	{
		return Inputs.ReturnUntouchedSceneColorForPostProcessing(GraphBuilder);
	}

	FRDGTextureDesc OutputDesc = SceneColor.Texture->Desc;
	OutputDesc.Flags |= TexCreate_UAV | TexCreate_ShaderResource;
	OutputDesc.Flags &= ~(TexCreate_FastVRAM);

	FRDGTextureRef OutputTexture = GraphBuilder.CreateTexture(OutputDesc, TEXT("TerMeshBlendOutput"));

	FTerMeshBlendCS::FParameters* PassParams = GraphBuilder.AllocParameters<FTerMeshBlendCS::FParameters>();
	PassParams->View = View.ViewUniformBuffer;
	PassParams->SceneTextures = Inputs.SceneTextures;
	PassParams->InputSceneColor = SceneColor.Texture;
	PassParams->OutputSceneColor = GraphBuilder.CreateUAV(OutputTexture);

	const FIntRect& ViewRect = SceneColor.ViewRect;
	PassParams->ViewRectMinSize = FIntVector4(ViewRect.Min.X, ViewRect.Min.Y, ViewRect.Width(), ViewRect.Height());

	FIntRect ClampedActive = Params.ActiveScreenRect;
	ClampedActive.Clip(ViewRect);
	if (Params.bIgnoreVolumes != 0 || Params.DebugView == 4)
	{
		ClampedActive = ViewRect;
	}
	PassParams->ActiveRectMinMax = FIntVector4(
		ClampedActive.Min.X,
		ClampedActive.Min.Y,
		ClampedActive.Max.X,
		ClampedActive.Max.Y);

	PassParams->BlendWidthsCm = Params.BlendWidthsCm;
	PassParams->Params0 = FVector4f(
		static_cast<float>(Params.SampleCount),
		Params.MaxScreenRadiusPx,
		Params.NoiseStrength,
		Params.SlopeAttenuation);
	PassParams->Params1 = FVector4f(
		Params.DepthOcclusionScale,
		static_cast<float>(Params.bTemporalDither),
		static_cast<float>(Params.DebugView),
		static_cast<float>(Params.bIgnoreVolumes));

	const uint32 SafeCount = FMath::Min<uint32>(Params.VolumeCount, FTerMeshBlendPassParams::MaxVolumes);
	PassParams->VolumeCount = SafeCount;
	for (uint32 i = 0; i < FTerMeshBlendPassParams::MaxVolumes; ++i)
	{
		if (i < SafeCount)
		{
			PassParams->VolumeTranslatedWorldToLocal[i] = Params.VolumeTranslatedWorldToLocal[i];
			PassParams->VolumeExtentAndFade[i] = Params.VolumeExtentAndFade[i];
		}
		else
		{
			PassParams->VolumeTranslatedWorldToLocal[i] = FMatrix44f::Identity;
			PassParams->VolumeExtentAndFade[i] = FVector4f::Zero();
		}
	}

	TShaderMapRef<FTerMeshBlendCS> ComputeShader(GetGlobalShaderMap(View.GetFeatureLevel()));
	const FIntVector GroupCount(
		FMath::DivideAndRoundUp(ViewRect.Width(), 8),
		FMath::DivideAndRoundUp(ViewRect.Height(), 8),
		1);

	FComputeShaderUtils::AddPass(
		GraphBuilder,
		RDG_EVENT_NAME("TerMeshBlend (%dx%d)", ViewRect.Width(), ViewRect.Height()),
		ComputeShader,
		PassParams,
		GroupCount);

	return FScreenPassTexture(OutputTexture, ViewRect);
}
