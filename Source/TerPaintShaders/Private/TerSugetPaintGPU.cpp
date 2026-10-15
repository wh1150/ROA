#include "TerSugetPaintGPU.h"

#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GlobalShader.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "ShaderParameterStruct.h"
#include "TextureResource.h"
#include "RHIStaticStates.h"
#include "DataDrivenShaderPlatformInfo.h"

class FTerSugetPaintCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FTerSugetPaintCS);
	SHADER_USE_PARAMETER_STRUCT(FTerSugetPaintCS, FGlobalShader);
public:
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER(FVector3f, CameraPosition)
		SHADER_PARAMETER(FVector3f, CameraForward)
		SHADER_PARAMETER(FVector3f, CameraRight)
		SHADER_PARAMETER(FVector3f, CameraUp)
		SHADER_PARAMETER_ARRAY(FVector4f, SurfaceStart, [8])
		SHADER_PARAMETER_ARRAY(FVector4f, SurfaceEnd, [8])
		SHADER_PARAMETER(FVector4f, BrushColor)
		SHADER_PARAMETER(float, AspectRatio)
		SHADER_PARAMETER(float, TanHalfFOV)
		SHADER_PARAMETER(float, BrushRadius)
		SHADER_PARAMETER(uint32, SegmentCount)
		SHADER_PARAMETER(uint32, Erase)
		SHADER_PARAMETER(FIntPoint, OutputSize)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, PositionMap)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, PreviousPaint)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, VisibleDepth)
		SHADER_PARAMETER_SAMPLER(SamplerState, PointSampler)
		SHADER_PARAMETER_SAMPLER(SamplerState, DepthSampler)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutputPaint)
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
	}
};

IMPLEMENT_GLOBAL_SHADER(FTerSugetPaintCS, "/TerPaint/Private/TerSugetPaint.usf", "MainCS", SF_Compute);

void DispatchSugetPaint(UTexture2D* PositionMap, UTexture* PreviousPaint,
	UTextureRenderTarget2D* VisibleDepth, UTextureRenderTarget2D* Output,
	const FTerSugetPaintGPUParameters& Parameters)
{
	FTextureResource* PositionResource = PositionMap->GetResource();
	FTextureResource* PreviousResource = PreviousPaint->GetResource();
	FTextureRenderTargetResource* DepthResource = VisibleDepth->GameThread_GetRenderTargetResource();
	FTextureRenderTargetResource* OutputResource = Output->GameThread_GetRenderTargetResource();
	const FIntPoint Size(Output->SizeX, Output->SizeY);
	ENQUEUE_RENDER_COMMAND(SugetPaint)([PositionResource, PreviousResource, DepthResource, OutputResource, Parameters, Size](FRHICommandListImmediate& RHICmdList)
	{
		FRDGBuilder GraphBuilder(RHICmdList);
		auto* Pass = GraphBuilder.AllocParameters<FTerSugetPaintCS::FParameters>();
		Pass->CameraPosition = Parameters.CameraPosition;
		Pass->CameraForward = Parameters.CameraForward;
		Pass->CameraRight = Parameters.CameraRight;
		Pass->CameraUp = Parameters.CameraUp;
		for (int32 Index = 0; Index < 8; ++Index)
		{
			Pass->SurfaceStart[Index] = Parameters.SurfaceStart[Index];
			Pass->SurfaceEnd[Index] = Parameters.SurfaceEnd[Index];
		}
		Pass->BrushColor = Parameters.Color;
		Pass->AspectRatio = Parameters.AspectRatio;
		Pass->TanHalfFOV = Parameters.TanHalfFOV;
		Pass->BrushRadius = Parameters.BrushRadius;
		Pass->SegmentCount = Parameters.SegmentCount;
		Pass->Erase = Parameters.Erase;
		Pass->OutputSize = Size;
		Pass->PositionMap = GraphBuilder.RegisterExternalTexture(CreateRenderTarget(PositionResource->TextureRHI, TEXT("SugetPositionMap")));
		Pass->PreviousPaint = GraphBuilder.RegisterExternalTexture(CreateRenderTarget(PreviousResource->TextureRHI, TEXT("SugetPreviousPaint")));
		Pass->VisibleDepth = GraphBuilder.RegisterExternalTexture(CreateRenderTarget(DepthResource->GetRenderTargetTexture(), TEXT("SugetVisibleDepth")));
		FRDGTextureRef OutputTexture = GraphBuilder.RegisterExternalTexture(CreateRenderTarget(OutputResource->GetRenderTargetTexture(), TEXT("SugetPaintOutput")));
		Pass->OutputPaint = GraphBuilder.CreateUAV(OutputTexture);
		Pass->DepthSampler = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
		Pass->PointSampler = TStaticSamplerState<SF_Point, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
		TShaderMapRef<FTerSugetPaintCS> Shader(GetGlobalShaderMap(GMaxRHIFeatureLevel));
		FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("Suget Paint"), Shader, Pass,
			FIntVector(FMath::DivideAndRoundUp(Size.X, 8), FMath::DivideAndRoundUp(Size.Y, 8), 1));
		GraphBuilder.SetTextureAccessFinal(OutputTexture, ERHIAccess::SRVMask);
		GraphBuilder.Execute();
	});
}
