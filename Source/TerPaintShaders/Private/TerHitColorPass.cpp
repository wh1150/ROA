#include "TerHitColorPass.h"

#include "Engine/TextureRenderTarget2D.h"
#include "GlobalShader.h"
#include "InstanceCulling/InstanceCullingContext.h"
#include "MaterialShaderType.h"
#include "MeshMaterialShader.h"
#include "MeshPassProcessor.inl"
#include "PostProcess/PostProcessInputs.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "SceneRendering.h"
#include "SceneTextureParameters.h"
#include "ScreenPass.h"
#include "ShaderParameterStruct.h"

class FTerHitMeshVS : public FMeshMaterialShader
{
	DECLARE_SHADER_TYPE(FTerHitMeshVS, MeshMaterial);
public:
	FTerHitMeshVS() = default;
	FTerHitMeshVS(const FMeshMaterialShaderType::CompiledShaderInitializerType& Initializer) : FMeshMaterialShader(Initializer) {}
	static bool ShouldCompilePermutation(const FMeshMaterialShaderPermutationParameters& P)
	{
		return IsTranslucentBlendMode(P.MaterialParameters) &&
			(P.MaterialParameters.bIsUsedWithNiagaraSprites || P.MaterialParameters.bIsUsedWithNiagaraMeshParticles);
	}
	static void ModifyCompilationEnvironment(const FMaterialShaderPermutationParameters& P, FShaderCompilerEnvironment& E)
	{
		FMeshMaterialShader::ModifyCompilationEnvironment(P, E);
		E.SetDefine(TEXT("TER_HIT_COLOR_PASS"), 1);
	}
};
class FTerHitMeshPS : public FMeshMaterialShader
{
	DECLARE_SHADER_TYPE(FTerHitMeshPS, MeshMaterial);
public:
	FTerHitMeshPS() = default;
	FTerHitMeshPS(const FMeshMaterialShaderType::CompiledShaderInitializerType& Initializer) : FMeshMaterialShader(Initializer) {}
	static bool ShouldCompilePermutation(const FMeshMaterialShaderPermutationParameters& P) { return FTerHitMeshVS::ShouldCompilePermutation(P); }
	static void ModifyCompilationEnvironment(const FMaterialShaderPermutationParameters& P, FShaderCompilerEnvironment& E) { FTerHitMeshVS::ModifyCompilationEnvironment(P, E); }
};
IMPLEMENT_MATERIAL_SHADER_TYPE(, FTerHitMeshVS, TEXT("/TerPaint/Private/TerHitColorMesh.usf"), TEXT("MainVS"), SF_Vertex);
IMPLEMENT_MATERIAL_SHADER_TYPE(, FTerHitMeshPS, TEXT("/TerPaint/Private/TerHitColorMesh.usf"), TEXT("MainPS"), SF_Pixel);

class FTerHitMeshProcessor : public FMeshPassProcessor
{
public:
	FTerHitMeshProcessor(const FSceneView& View, FMeshPassDrawListContext* Context)
		: FMeshPassProcessor(EMeshPass::Num, nullptr, View.GetFeatureLevel(), &View, Context) {}
	virtual void AddMeshBatch(const FMeshBatch& Mesh, uint64 Mask, const FPrimitiveSceneProxy* Proxy, int32 StaticMeshId = -1) override
	{
		const FMaterialRenderProxy* MaterialProxy = Mesh.MaterialRenderProxy;
		const FMaterial& Material = MaterialProxy->GetMaterialWithFallback(FeatureLevel, MaterialProxy);
		FMaterialShaderTypes Types;
		Types.AddShaderType<FTerHitMeshVS>(); Types.AddShaderType<FTerHitMeshPS>();
		FMaterialShaders Found;
		if (!Material.TryGetShaders(Types, Mesh.VertexFactory->GetType(), Found)) return;
		TMeshProcessorShaders<FTerHitMeshVS, FTerHitMeshPS> Shaders;
		Found.TryGetVertexShader(Shaders.VertexShader); Found.TryGetPixelShader(Shaders.PixelShader);
		FMeshPassProcessorRenderState State;
		State.SetDepthStencilState(TStaticDepthStencilState<false, CF_DepthNearOrEqual>::GetRHI());
		State.SetBlendState(TStaticBlendState<CW_RGB, BO_Add, BF_SourceAlpha, BF_One>::GetRHI());
		FMeshMaterialShaderElementData Data;
		Data.InitializeMeshMaterialData(ViewIfDynamicMeshCommand, Proxy, Mesh, StaticMeshId, false);
		BuildMeshDrawCommands(Mesh, Mask, Proxy, *MaterialProxy, Material, State, Shaders, FM_Solid, CM_None,
			FMeshDrawCommandSortKey::Default, EMeshPassFeatures::Default, Data);
	}
};

class FTerHitBloomCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FTerHitBloomCS);
	SHADER_USE_PARAMETER_STRUCT(FTerHitBloomCS, FGlobalShader);
public:
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, HitColor)
		SHADER_PARAMETER_SAMPLER(SamplerState, HitSampler)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, Result)
		SHADER_PARAMETER(FIntVector4, Rect)
		SHADER_PARAMETER(FVector2f, OutputSize)
		SHADER_PARAMETER(float, BloomIntensity)
	END_SHADER_PARAMETER_STRUCT()
};
IMPLEMENT_GLOBAL_SHADER(FTerHitBloomCS, "/TerPaint/Private/TerHitBloom.usf", "MainCS", SF_Compute);

BEGIN_SHADER_PARAMETER_STRUCT(FTerHitRasterParameters, )
	SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
	SHADER_PARAMETER_RDG_UNIFORM_BUFFER(FSceneUniformParameters, Scene)
	SHADER_PARAMETER_RDG_UNIFORM_BUFFER(FInstanceCullingGlobalUniforms, InstanceCulling)
	SHADER_PARAMETER_RDG_UNIFORM_BUFFER(FSceneTextureUniformParameters, SceneTextures)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

FTerHitColorPass::FTerHitColorPass(const FAutoRegister& Register, UWorld* World) : FWorldSceneViewExtension(Register, World) {}

void FTerHitColorPass::Update(const TArray<FPrimitiveComponentId>& Components, UTextureRenderTarget2D* Target)
{
	check(IsInGameThread());
	FScopeLock Guard(&Lock);
	Selected = Components;
	Output = Target && !Components.IsEmpty() ? Target->GetResource()->TextureRHI : nullptr;
}

void FTerHitColorPass::PrePostProcessPass_RenderThread(FRDGBuilder& GraphBuilder, const FSceneView& InView, const FPostProcessingInputs& Inputs)
{
	if (InView.bIsSceneCapture || !InView.bIsViewInfo) return;
	TArray<FPrimitiveComponentId> Components;
	FTextureRHIRef Target;
	{
		FScopeLock Guard(&Lock);
		Components = Selected; Target = Output;
	}
	if (Components.IsEmpty() || !Target) return;
	const FViewInfo& View = static_cast<const FViewInfo&>(InView);
	TArray<FMeshBatchAndRelevance> Meshes;
	for (const FMeshBatchAndRelevance& Mesh : View.DynamicMeshElements)
	{
		if (Components.Contains(Mesh.PrimitiveSceneProxy->GetPrimitiveComponentId())) Meshes.Add(Mesh);
	}
	FRDGTextureRef Depth = Inputs.SceneTextures->GetParameters()->SceneDepthTexture;
	FRDGTextureRef Color = GraphBuilder.CreateTexture(FRDGTextureDesc::Create2D(Depth->Desc.Extent, PF_FloatRGBA,
		FClearValueBinding::Black, TexCreate_RenderTargetable | TexCreate_ShaderResource), TEXT("TerHit.Small.Color"));
	AddClearRenderTargetPass(GraphBuilder, Color);
	if (!Meshes.IsEmpty())
	{
		auto* P = GraphBuilder.AllocParameters<FTerHitRasterParameters>();
		P->View = View.ViewUniformBuffer; P->SceneTextures = Inputs.SceneTextures;
		P->Scene = View.GetSceneUniforms().GetBuffer(GraphBuilder);
		// This immediate dynamic mesh pass does not build GPU instance-culling commands.
		// Bind the engine's direct-draw buffer explicitly instead of inheriting a static slot.
		P->InstanceCulling = FInstanceCullingContext::CreateDummyInstanceCullingUniformBuffer(GraphBuilder);
		P->RenderTargets[0] = FRenderTargetBinding(Color, ERenderTargetLoadAction::ELoad);
		P->RenderTargets.DepthStencil = FDepthStencilBinding(Depth, ERenderTargetLoadAction::ELoad, ERenderTargetLoadAction::ELoad, FExclusiveDepthStencil::DepthRead_StencilNop);
		AddDrawDynamicMeshPass(GraphBuilder, RDG_EVENT_NAME("TerHit.Small.SelectedVFX"), P, View, View.ViewRect,
			[Meshes = MoveTemp(Meshes), &View](FDynamicPassMeshDrawListContext* Context)
			{
				FTerHitMeshProcessor Processor(View, Context);
				for (const auto& Mesh : Meshes) Processor.AddMeshBatch(*Mesh.Mesh, ~0ull, Mesh.PrimitiveSceneProxy);
			});
	}
	FRDGTextureRef Destination = GraphBuilder.RegisterExternalTexture(CreateRenderTarget(Target, TEXT("TerHit.Small.Output")));
	const FIntPoint Size = Destination->Desc.Extent;
	FRDGTextureRef Processed = GraphBuilder.CreateTexture(FRDGTextureDesc::Create2D(Size, PF_FloatRGBA, FClearValueBinding::Black,
		TexCreate_UAV | TexCreate_ShaderResource), TEXT("TerHit.Small.Bloom"));
	auto* B = GraphBuilder.AllocParameters<FTerHitBloomCS::FParameters>();
	B->HitColor = Color; B->HitSampler = TStaticSamplerState<SF_Bilinear>::GetRHI(); B->Result = GraphBuilder.CreateUAV(Processed);
	B->Rect = FIntVector4(View.ViewRect.Min.X, View.ViewRect.Min.Y, View.ViewRect.Width(), View.ViewRect.Height());
	B->OutputSize = FVector2f(Size); B->BloomIntensity = View.FinalPostProcessSettings.BloomIntensity;
	TShaderMapRef<FTerHitBloomCS> Shader(View.ShaderMap);
	FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("TerHit.Small.BloomTone"), Shader, B, FComputeShaderUtils::GetGroupCount(Size, FIntPoint(8, 8)));
	AddDrawTexturePass(GraphBuilder, View, Processed, Destination);
}
