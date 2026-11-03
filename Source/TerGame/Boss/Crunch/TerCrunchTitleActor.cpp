#include "Boss/Crunch/TerCrunchTitleActor.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Text3DComponent.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

void ATerCrunchTitleActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	InitializeText();
}

void ATerCrunchTitleActor::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	InitializeText();
}

void ATerCrunchTitleActor::InitializeText()
{
	UText3DComponent* Renderer = GetText3DComponent();
	if (!Renderer->OnTextGenerated().IsBoundToObject(this))
	{
		Renderer->OnTextGenerated().AddUObject(this, &ThisClass::HandleTextGenerated);
	}
	LastAppliedProgress = -1.0f;
	SetDecodeProgress(DecodeProgress);
	HandleTextGenerated();
}

void ATerCrunchTitleActor::HandleTextGenerated()
{
	// Text3D가 글자 컴포넌트를 교체할 수 있으므로 생성 완료 시점에 스텐실을 적용한다.
	const int32 Stencil = FMath::Clamp(TitleStencil, 1, 255);
	TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		Primitive->SetCustomDepthStencilValue(Stencil);
		Primitive->SetRenderCustomDepth(true);
	}
	RefreshShadow();
}

void ATerCrunchTitleActor::HideShadow()
{
	for (UStaticMeshComponent* Shadow : ShadowMeshes)
	{
		Shadow->SetVisibility(false);
	}
}

void ATerCrunchTitleActor::RefreshShadow()
{
	if (!bEnableShadow || !ShadowMaterial)
	{
		HideShadow();
		return;
	}
	if (!ShadowMID || ShadowMID->Parent != ShadowMaterial)
	{
		ShadowMID = UMaterialInstanceDynamic::Create(ShadowMaterial, this);
	}
	static const FName ShadowColorParameter(TEXT("ShadowColor"));
	ShadowMID->SetVectorParameterValue(ShadowColorParameter, ShadowColor);

	UText3DComponent* Renderer = GetText3DComponent();
	TInlineComponentArray<UStaticMeshComponent*> Sources(this);
	const int32 Stencil = FMath::Clamp(TitleStencil, 1, 255);
	int32 ShadowIndex = 0;
	for (UStaticMeshComponent* Source : Sources)
	{
		// Text3D가 현재 사용 중인 글자만 복제하며, 그림자와 미등록 glyph 풀은 제외한다.
		if (!Source->IsIn(Renderer) || !Source->IsRegistered() || !Source->GetStaticMesh())
		{
			continue;
		}
		if (!ShadowMeshes.IsValidIndex(ShadowIndex))
		{
			UStaticMeshComponent* Shadow = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
			Shadow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Shadow->SetGenerateOverlapEvents(false);
			Shadow->SetCastShadow(false);
			Shadow->SetVisibility(false);
			Shadow->SetupAttachment(Renderer);
			Shadow->RegisterComponent();
			ShadowMeshes.Add(Shadow);
		}
		UStaticMeshComponent* Shadow = ShadowMeshes[ShadowIndex++];
		Shadow->SetStaticMesh(Source->GetStaticMesh());
		for (int32 MaterialIndex = 0; MaterialIndex < Source->GetNumMaterials(); ++MaterialIndex)
		{
			Shadow->SetMaterial(MaterialIndex, ShadowMID);
		}
		FTransform Transform = Source->GetComponentTransform().GetRelativeTransform(
			Renderer->GetComponentTransform());
		Transform.AddToTranslation(ShadowOffset);
		Shadow->SetRelativeTransform(Transform);
		Shadow->SetTranslucentSortPriority(Source->TranslucencySortPriority - 1);
		Shadow->SetCustomDepthStencilValue(Stencil);
		Shadow->SetRenderCustomDepth(true);
		Shadow->SetVisibility(Source->IsVisible());
	}
	for (; ShadowIndex < ShadowMeshes.Num(); ++ShadowIndex)
	{
		ShadowMeshes[ShadowIndex]->SetVisibility(false);
	}
}

void ATerCrunchTitleActor::SetDecodeProgress(float InProgress)
{
	DecodeProgress = FMath::Clamp(InProgress, 0.0f, 1.0f);
	const FString& Source = Title.ToString();
	if (CachedTitle != Source || CachedCharacters != ShuffleCharacters)
	{
		CachedTitle = Source;
		CachedCharacters = ShuffleCharacters;
		DecodeCache = UTerUIEffectLibrary::PrepareTextDecode(CachedTitle, CachedCharacters);
		LastAppliedProgress = -1.0f;
	}
	if (DecodeProgress == LastAppliedProgress)
	{
		return;
	}
	LastAppliedProgress = DecodeProgress;

	// 문자열이 달라질 때만 Text3D에 geometry 갱신을 요청한다.
	UText3DComponent* Renderer = GetText3DComponent();
	const FText Display = DecodeProgress >= 1.0f ? Title : FText::FromString(
		UTerUIEffectLibrary::EvaluateTextDecode(DecodeCache, DecodeProgress));
	if (!Renderer->GetText().EqualTo(Display))
	{
		Renderer->SetText(Display);
	}
}
