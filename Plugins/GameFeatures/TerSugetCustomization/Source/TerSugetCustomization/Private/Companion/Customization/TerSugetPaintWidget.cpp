#include "Companion/Customization/TerSugetPaintWidget.h"

#include "Companion/Customization/TerSugetPaintComponent.h"
#include "Companion/TerSuget.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "Character/Suget/TerSugetFaceComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Math/Float16Color.h"
#include "TerSugetPaintGPU.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/DrawElementTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/SlateDelegates.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	void DrawBrushCircle(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry,
		const FVector2D& Center, float Radius, const FLinearColor& Color)
	{
		TArray<FVector2D> Points;
		for (int32 Index = 0; Index <= 64; ++Index)
		{
			const float Angle = Index * 2.0f * PI / 64;
			Points.Add(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Points,
			ESlateDrawEffect::None, Color.GetLuminance() < 0.15f ? FLinearColor::White : FLinearColor::Black, true, 3.5f);
		FSlateDrawElement::MakeLines(Elements, Layer + 1, Geometry.ToPaintGeometry(), Points,
			ESlateDrawEffect::None, Color, true, 1.5f);
	}

	FLinearColor HSVToBrushColor(const FLinearColor& HSV)
	{
		return HSV.HSVToLinearRGB();
	}

	class SSugetColorCanvas : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSugetColorCanvas) : _HueStrip(false) {}
			SLATE_ATTRIBUTE(FLinearColor, HSV)
			SLATE_ARGUMENT(bool, HueStrip)
			SLATE_EVENT(FOnLinearColorValueChanged, OnChanged)
		SLATE_END_ARGS()
		void Construct(const FArguments& Args)
		{
			HSV = Args._HSV;
			bHueStrip = Args._HueStrip;
			OnChanged = Args._OnChanged;
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(220, bHueStrip ? 22 : 160); }
		virtual bool ComputeVolatility() const override { return SLeafWidget::ComputeVolatility() || HSV.IsBound(); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Elements,
			int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FVector2D Size = Geometry.GetLocalSize();
			const FLinearColor Selected = HSV.Get();
			TArray<FSlateGradientStop> Stops;
			if (bHueStrip)
			{
				for (int32 Index = 0; Index <= 6; ++Index)
					Stops.Add(FSlateGradientStop(FVector2D(Size.X * Index / 6, 0), HSVToBrushColor(FLinearColor(Index * 60, 1, 1, 1))));
				FSlateDrawElement::MakeGradient(Elements, Layer, Geometry.ToPaintGeometry(), Stops, Orient_Vertical);
				TArray<FVector2D> Marker = {FVector2D(Size.X * Selected.R / 360, 0), FVector2D(Size.X * Selected.R / 360, Size.Y)};
				FSlateDrawElement::MakeLines(Elements, Layer + 1, Geometry.ToPaintGeometry(), Marker, ESlateDrawEffect::None, FLinearColor::Black, true, 4);
				FSlateDrawElement::MakeLines(Elements, Layer + 2, Geometry.ToPaintGeometry(), Marker, ESlateDrawEffect::None, FLinearColor::White, true, 2);
			}
			else
			{
				Stops.Add(FSlateGradientStop(FVector2D::ZeroVector, FLinearColor::White));
				Stops.Add(FSlateGradientStop(FVector2D(Size.X, 0), HSVToBrushColor(FLinearColor(Selected.R, 1, 1, 1))));
				FSlateDrawElement::MakeGradient(Elements, Layer, Geometry.ToPaintGeometry(), Stops, Orient_Vertical);
				Stops = {FSlateGradientStop(FVector2D::ZeroVector, FLinearColor(0, 0, 0, 0)),
					FSlateGradientStop(FVector2D(0, Size.Y), FLinearColor::Black)};
				FSlateDrawElement::MakeGradient(Elements, Layer + 1, Geometry.ToPaintGeometry(), Stops, Orient_Horizontal);
				DrawBrushCircle(Elements, Layer + 2, Geometry, FVector2D(Selected.G * Size.X, (1 - Selected.B) * Size.Y), 5, FLinearColor::White);
			}
			return Layer + 3;
		}
		void Select(const FGeometry& Geometry, const FPointerEvent& Event)
		{
			const FVector2D Size = Geometry.GetLocalSize();
			if (Size.X <= 0 || Size.Y <= 0) return;
			const FVector2D Position = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
			FLinearColor Selected = HSV.Get();
			if (bHueStrip) Selected.R = FMath::Min(FMath::Clamp(Position.X / Size.X, 0.0, 1.0) * 360, 359.999);
			else { Selected.G = FMath::Clamp(Position.X / Size.X, 0.0, 1.0); Selected.B = 1 - FMath::Clamp(Position.Y / Size.Y, 0.0, 1.0); }
			OnChanged.ExecuteIfBound(Selected);
			Invalidate(EInvalidateWidgetReason::Paint);
		}
		virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
			Select(Geometry, Event);
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
		virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			if (!HasMouseCapture()) return FReply::Unhandled();
			Select(Geometry, Event);
			return FReply::Handled();
		}
		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() == EKeys::LeftMouseButton && HasMouseCapture()) return FReply::Handled().ReleaseMouseCapture();
			return FReply::Unhandled();
		}
	private:
		TAttribute<FLinearColor> HSV;
		FOnLinearColorValueChanged OnChanged;
		bool bHueStrip = false;
	};

	class SSugetPaintViewport : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSugetPaintViewport) {} SLATE_ARGUMENT(UTerSugetPaintWidget*, Painter) SLATE_END_ARGS()
		void Construct(const FArguments& Args)
		{
			Painter = Args._Painter;
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(600, 600); }
		virtual bool ComputeVolatility() const override { return true; }
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Elements,
			int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FVector2D Size = Geometry.GetLocalSize();
			if (Painter.IsValid() && IsHovered() && !bOrbiting && Size.X > 0 && Size.Y > 0)
			{
				const FVector2D CursorUV = Geometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos()) / Size;
				float RadiusUV;
				if (CursorUV.X >= 0 && CursorUV.X <= 1 && CursorUV.Y >= 0 && CursorUV.Y <= 1 && Painter->GetBrushPreview(CursorUV, RadiusUV))
				{
					DrawBrushCircle(Elements, Layer + 1, Geometry, CursorUV * Size, RadiusUV * Size.X, Painter->GetBrushPreviewColor());
					return Layer + 2;
				}
			}
			return Layer;
		}
		bool GetUV(const FGeometry& Geometry, const FPointerEvent& Event, FVector2D& UV) const
		{
			const FVector2D Size = Geometry.GetLocalSize();
			if (Size.X <= 0 || Size.Y <= 0) return false;
			UV = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()) / Size;
			return UV.X >= 0 && UV.X <= 1 && UV.Y >= 0 && UV.Y <= 1;
		}
		virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			if (!Painter.IsValid()) return FReply::Unhandled();
			if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
			{
				FVector2D UV;
				if (!GetUV(Geometry, Event, UV)) return FReply::Unhandled();
				bDrawing = true;
				Painter->BeginStroke();
				Painter->PaintAt(UV);
			}
			else if (Event.GetEffectingButton() == EKeys::RightMouseButton) bOrbiting = true;
			else return FReply::Unhandled();
			return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this));
		}
		virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			Invalidate(EInvalidateWidgetReason::Paint);
			if (!Painter.IsValid() || !HasMouseCapture()) return FReply::Unhandled();
			if (bOrbiting) Painter->Orbit(Event.GetCursorDelta() / Geometry.Scale);
			else if (bDrawing)
			{
				FVector2D UV;
				if (GetUV(Geometry, Event, UV)) Painter->PaintAt(UV);
				else Painter->BeginStroke();
			}
			return FReply::Handled();
		}
		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() == EKeys::LeftMouseButton) bDrawing = false;
			if (Event.GetEffectingButton() == EKeys::RightMouseButton) bOrbiting = false;
			return FReply::Handled().ReleaseMouseCapture();
		}
		virtual void OnMouseCaptureLost(const FCaptureLostEvent&) override { bDrawing = bOrbiting = false; }
		virtual void OnMouseLeave(const FPointerEvent& Event) override
		{
			SLeafWidget::OnMouseLeave(Event);
			Invalidate(EInvalidateWidgetReason::Paint);
		}
		virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent& Event) override
		{
			if (Painter.IsValid()) Painter->Zoom(Event.GetWheelDelta());
			Invalidate(EInvalidateWidgetReason::Paint);
			return FReply::Handled();
		}
	private:
		TWeakObjectPtr<UTerSugetPaintWidget> Painter;
		bool bDrawing = false, bOrbiting = false;
	};
}

UTerSugetPaintWidget::UTerSugetPaintWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(
		TEXT("/TerSugetCustomization/Preview/SKM_SugetBodyPaintPreview.SKM_SugetBodyPaintPreview"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Visor(
		TEXT("/TerSugetCustomization/Preview/SM_SugetVisorPaintPreview.SM_SugetVisorPaintPreview"));
	PreviewMesh = Body.Object;
	PreviewVisorMesh = Visor.Object;
}

bool UTerSugetPaintWidget::InitializePainter(ATerSuget* InSuget)
{
	Suget = InSuget;
	PaintComponent = IsValid(Suget) ? Suget->FindComponentByClass<UTerSugetPaintComponent>() : nullptr;
	if (!PaintComponent || !PreviewMesh || !PreviewVisorMesh) return false;
	OriginalPositive = PaintComponent->GetPixels(true);
	OriginalNegative = PaintComponent->GetPixels(false);
	OriginalVisor = PaintComponent->GetVisorPixels();
	bHasPaintBaseline = true;
	PaintBody = Suget->GetSugetMesh();
	if (!PaintBody || !PaintBody->GetSkeletalMeshAsset()) return false;
	// Keep the actual in-game pose while editing, then restore every tick setting on close.
	bOriginalActorTick = Suget->IsActorTickEnabled();
	bOriginalPauseAnims = PaintBody->bPauseAnims;
	OriginalForcedLOD = PaintBody->GetForcedLOD();
	Suget->SetActorTickEnabled(false);
	TArray<UActorComponent*> Components;
	Suget->GetComponents(Components);
	for (UActorComponent* Component : Components)
	{
		ComponentTicks.Add({Component, Component->IsComponentTickEnabled()});
		Component->SetComponentTickEnabled(false);
	}
	PaintBody->bPauseAnims = true;
	PaintBody->SetForcedLOD(1);
	bActorFrozen = true;
	if (UTerSugetFaceComponent* Face = Suget->FindComponentByClass<UTerSugetFaceComponent>())
	{
		TArray<UStaticMeshComponent*> Meshes;
		Suget->GetComponents(Meshes);
		for (UStaticMeshComponent* Source : Meshes)
			if (Source->GetMaterialIndex(Face->MaterialSlot) != INDEX_NONE) { PaintVisor = Source; break; }
	}
	PaintCamera = GetWorld()->SpawnActor<ACameraActor>();
	PaintCenter = PaintBody->Bounds.Origin;
	Distance = FMath::Max(PaintBody->Bounds.SphereRadius * 3.0f, 30.0f);
	Yaw = PaintBody->GetComponentRotation().Yaw + 90.0f;
	UCameraComponent* Camera = PaintCamera->GetCameraComponent();
	Camera->FieldOfView = 35.0f;
	Camera->bConstrainAspectRatio = false;
	Camera->bOverrideAspectRatioAxisConstraint = true;
	Camera->AspectRatioAxisConstraint = AspectRatio_MaintainXFOV;
	if (APlayerController* Player = GetOwningPlayer())
	{
		OriginalViewTarget = Player->GetViewTarget();
		bOriginalAutoManageCamera = Player->bAutoManageActiveCameraTarget;
		if (Player->PlayerCameraManager)
		{
			const FMinimalViewInfo& View = Player->PlayerCameraManager->GetCameraCacheView();
			Camera->PostProcessSettings = View.PostProcessSettings;
			Camera->PostProcessBlendWeight = View.PostProcessBlendWeight;
		}
		Player->bAutoManageActiveCameraTarget = false;
		Player->SetViewTarget(PaintCamera);
		bOwnsCamera = true;
	}
	// Only depth is captured offscreen. Visible colour is the player's real game viewport.
	DepthTexture = NewObject<UTextureRenderTarget2D>(this);
	DepthTexture->Filter = TF_Nearest;
	DepthTexture->InitCustomFormat(1024, 1024, PF_R32_FLOAT, true);
	DepthCapture = NewObject<USceneCaptureComponent2D>(PaintCamera);
	DepthCapture->SetupAttachment(Camera);
	DepthCapture->TextureTarget = DepthTexture;
	DepthCapture->CaptureSource = SCS_SceneDepth;
	// Independent captures disturb the main view's temporal exposure during dragging.
	// A player viewport supplies the renderer; editor-only geometry tests have no player view.
	DepthCapture->bRenderInMainRenderer = GetOwningPlayer() != nullptr;
	DepthCapture->bMainViewFamily = DepthCapture->bRenderInMainRenderer;
	DepthCapture->FOVAngle = Camera->FieldOfView;
	TArray<FEngineShowFlagsSetting> DepthFlags;
	for (const TCHAR* Name : {TEXT("Lighting"), TEXT("GlobalIllumination"), TEXT("ReflectionEnvironment"), TEXT("DynamicShadows"), TEXT("PostProcessing")})
	{
		FEngineShowFlagsSetting& Setting = DepthFlags.AddDefaulted_GetRef();
		Setting.ShowFlagName = Name;
		Setting.Enabled = false;
	}
	DepthCapture->SetShowFlagSettings(DepthFlags);
	DepthCapture->bAlwaysPersistRenderingState = true;
	DepthCapture->bCaptureEveryFrame = false;
	DepthCapture->bCaptureOnMovement = false;
	DepthCapture->RegisterComponent();
	UpdateViewportAspect();
	if (!BuildTriangles()) { CleanupPainterScene(); return false; }
	BuildPositionMaps();
	for (int32 Index = 0; Index < 6; ++Index)
	{
		UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(PaintComponent);
		Target->bCanCreateUAV = true;
		Target->InitCustomFormat(UTerSugetPaintComponent::TextureSize, UTerSugetPaintComponent::TextureSize, PF_FloatRGBA, true);
		PaintTargets.Add(Target);
	}
	UpdateCamera();
	SetIsFocusable(true);
	return true;
}

bool UTerSugetPaintWidget::BuildTriangles()
{
	FSkeletalMeshRenderData* RenderData = PreviewMesh->GetResourceForRendering();
	if (!RenderData || RenderData->LODRenderData.IsEmpty()) return false;
	FSkeletalMeshLODRenderData& LOD = RenderData->LODRenderData[0];
	// The CPU-accessible copy supplies geometry only; the game mesh supplies current bone matrices.
	TArray<FMatrix44f> RefToLocal;
	PaintBody->GetCurrentRefToLocalMatrices(RefToLocal, 0);
	FSkinWeightVertexBuffer* Weights = LOD.GetSkinWeightVertexBuffer();
	if (!Weights || RefToLocal.IsEmpty()) return false;
	TArray<FVector> Vertices;
	Vertices.Reserve(LOD.GetNumVertices());
	for (uint32 Index = 0; Index < LOD.GetNumVertices(); ++Index)
		Vertices.Add(FVector(USkinnedMeshComponent::GetSkinnedVertexPosition(PaintBody, Index, LOD, *Weights, RefToLocal)));
	TArray<uint32> Indices;
	LOD.MultiSizeIndexContainer.GetIndexBuffer(Indices);
	if (Vertices.IsEmpty() || Indices.IsEmpty()) return false;
	for (const FSkelMeshRenderSection& Section : LOD.RenderSections)
	{
		for (uint32 Index = Section.BaseIndex; Index < Section.BaseIndex + Section.NumTriangles * 3; Index += 3)
		{
			if (!Indices.IsValidIndex(Index + 2) || !Vertices.IsValidIndex(Indices[Index]) ||
				!Vertices.IsValidIndex(Indices[Index + 1]) || !Vertices.IsValidIndex(Indices[Index + 2])) return false;
			const uint32 A = Indices[Index], B = Indices[Index + 1], C = Indices[Index + 2];
			FPaintTriangle& Triangle = Triangles.AddDefaulted_GetRef();
			Triangle.A = Vertices[A]; Triangle.B = Vertices[B]; Triangle.C = Vertices[C];
			Triangle.UVA = FVector2D(LOD.StaticVertexBuffers.StaticMeshVertexBuffer.GetVertexUV(A, 0));
			Triangle.UVB = FVector2D(LOD.StaticVertexBuffers.StaticMeshVertexBuffer.GetVertexUV(B, 0));
			Triangle.UVC = FVector2D(LOD.StaticVertexBuffers.StaticMeshVertexBuffer.GetVertexUV(C, 0));
			Triangle.ReferenceX = FVector3f(LOD.StaticVertexBuffers.PositionVertexBuffer.VertexPosition(A).X,
				LOD.StaticVertexBuffers.PositionVertexBuffer.VertexPosition(B).X, LOD.StaticVertexBuffers.PositionVertexBuffer.VertexPosition(C).X);
			Triangle.PaintLayer = Section.MaterialIndex == 0 ? 0 : INDEX_NONE;
		}
	}
	if (PaintVisor)
	{
		const FStaticMeshLODResources& VisorLOD = PreviewVisorMesh->GetRenderData()->LODResources[0];
		const FTransform ToBody = PaintVisor->GetComponentTransform().GetRelativeTransform(PaintBody->GetComponentTransform());
		for (int32 Index = 0; Index < VisorLOD.IndexBuffer.GetNumIndices(); Index += 3)
		{
			FPaintTriangle& T = Triangles.AddDefaulted_GetRef();
			const uint32 A = VisorLOD.IndexBuffer.GetIndex(Index), B = VisorLOD.IndexBuffer.GetIndex(Index + 1), C = VisorLOD.IndexBuffer.GetIndex(Index + 2);
			T.A = ToBody.TransformPosition(FVector(VisorLOD.VertexBuffers.PositionVertexBuffer.VertexPosition(A)));
			T.B = ToBody.TransformPosition(FVector(VisorLOD.VertexBuffers.PositionVertexBuffer.VertexPosition(B)));
			T.C = ToBody.TransformPosition(FVector(VisorLOD.VertexBuffers.PositionVertexBuffer.VertexPosition(C)));
			T.UVA = FVector2D(VisorLOD.VertexBuffers.StaticMeshVertexBuffer.GetVertexUV(A, 0));
			T.UVB = FVector2D(VisorLOD.VertexBuffers.StaticMeshVertexBuffer.GetVertexUV(B, 0));
			T.UVC = FVector2D(VisorLOD.VertexBuffers.StaticMeshVertexBuffer.GetVertexUV(C, 0));
			T.PaintLayer = 1;
		}
	}
	return !Triangles.IsEmpty();
}

void UTerSugetPaintWidget::UpdateViewportAspect()
{
	int32 Width = 0, Height = 0;
	if (APlayerController* Player = GetOwningPlayer()) Player->GetViewportSize(Width, Height);
	if (Width <= 0 || Height <= 0) return;
	const float Aspect = float(Width) / Height;
	if (FMath::IsNearlyEqual(Aspect, ViewAspect)) return;
	FlushPendingPaint();
	ViewAspect = Aspect;
	DepthTexture->ResizeTarget(1024, FMath::Max(1, FMath::RoundToInt(1024 / Aspect)));
	bHasPreviousPoint = false;
	UpdateCamera();
}

void UTerSugetPaintWidget::UpdateCamera()
{
	const FVector Offset = FRotator(Pitch, Yaw, 0).Vector() * Distance * FMath::Max(ViewAspect, 1.0f);
	PaintCamera->SetActorLocationAndRotation(PaintCenter + Offset, (-Offset).Rotation());
	DepthCapture->CaptureScene();
}

void UTerSugetPaintWidget::Orbit(const FVector2D& Delta)
{
	FlushPendingPaint();
	Yaw += Delta.X * 0.4f;
	Pitch = FMath::Clamp(Pitch + Delta.Y * 0.4f, -75.0f, 75.0f);
	BeginStroke();
	UpdateCamera();
}

void UTerSugetPaintWidget::Zoom(float Delta)
{
	FlushPendingPaint();
	const float Radius = PaintBody->Bounds.SphereRadius;
	Distance = FMath::Clamp(Distance * FMath::Pow(0.9f, Delta), Radius * 1.3f, Radius * 5.0f);
	BeginStroke();
	UpdateCamera();
}

bool UTerSugetPaintWidget::TraceSurface(const FVector2D& ScreenUV, FVector& OutPoint, FVector& OutDirection) const
{
	const FTransform CameraTransform = DepthCapture->GetComponentTransform();
	const float TanFOV = FMath::Tan(FMath::DegreesToRadians(DepthCapture->FOVAngle * 0.5f));
	const FVector WorldDirection = CameraTransform.TransformVectorNoScale(FVector(1, (ScreenUV.X * 2 - 1) * TanFOV, (1 - ScreenUV.Y * 2) * TanFOV / ViewAspect)).GetSafeNormal();
	const FTransform MeshTransform = PaintBody->GetComponentTransform();
	const FVector Origin = MeshTransform.InverseTransformPosition(CameraTransform.GetLocation());
	OutDirection = MeshTransform.InverseTransformVector(WorldDirection).GetSafeNormal();
	float Nearest = TNumericLimits<float>::Max();
	bool bHitBody = false;
	// Trace both meshes; the closest surface controls the cursor and occlusion.
	for (const FPaintTriangle& T : Triangles)
	{
		const FVector Edge1 = T.B - T.A, Edge2 = T.C - T.A;
		const FVector P = FVector::CrossProduct(OutDirection, Edge2);
		const double Det = FVector::DotProduct(Edge1, P);
		if (FMath::Abs(Det) < 1.e-8) continue;
		const FVector Offset = Origin - T.A;
		const double U = FVector::DotProduct(Offset, P) / Det;
		if (U < 0 || U > 1) continue;
		const FVector Q = FVector::CrossProduct(Offset, Edge1);
		const double V = FVector::DotProduct(OutDirection, Q) / Det;
		if (V < 0 || U + V > 1) continue;
		const double HitDistance = FVector::DotProduct(Edge2, Q) / Det;
		if (HitDistance > 0 && HitDistance < Nearest)
		{
			Nearest = HitDistance;
			OutPoint = Origin + OutDirection * HitDistance;
			bHitBody = T.PaintLayer != INDEX_NONE;
		}
	}
	return bHitBody;
}

void UTerSugetPaintWidget::BuildPositionMaps()
{
	constexpr int32 Size = UTerSugetPaintComponent::TextureSize;
	TArray<FFloat16Color> Positive, Negative, Visor;
	Positive.Init(FFloat16Color(FLinearColor::Transparent), Size * Size);
	Negative = Positive;
	Visor = Positive;
	// Bake UV -> frozen in-game pose once on opening. No CPU rasterization occurs during a stroke.
	for (const FPaintTriangle& T : Triangles)
	{
		if (T.PaintLayer == INDEX_NONE) continue;
		const FVector2D E1 = T.UVB - T.UVA, E2 = T.UVC - T.UVA;
		const double Det = E1.X * E2.Y - E1.Y * E2.X;
		if (FMath::Abs(Det) < 1.e-10) continue;
		const int32 MinX = FMath::Clamp(FMath::FloorToInt(FMath::Min3(T.UVA.X, T.UVB.X, T.UVC.X) * Size), 0, Size - 1);
		const int32 MaxX = FMath::Clamp(FMath::CeilToInt(FMath::Max3(T.UVA.X, T.UVB.X, T.UVC.X) * Size), 0, Size - 1);
		const int32 MinY = FMath::Clamp(FMath::FloorToInt(FMath::Min3(T.UVA.Y, T.UVB.Y, T.UVC.Y) * Size), 0, Size - 1);
		const int32 MaxY = FMath::Clamp(FMath::CeilToInt(FMath::Max3(T.UVA.Y, T.UVB.Y, T.UVC.Y) * Size), 0, Size - 1);
		for (int32 Y = MinY; Y <= MaxY; ++Y) for (int32 X = MinX; X <= MaxX; ++X)
		{
			const FVector2D UV = FVector2D((X + 0.5) / Size, (Y + 0.5) / Size) - T.UVA;
			const double U = (UV.X * E2.Y - UV.Y * E2.X) / Det;
			const double V = (E1.X * UV.Y - E1.Y * UV.X) / Det;
			if (U < 0 || V < 0 || U + V > 1) continue;
			const FVector Point = T.A + (T.B - T.A) * U + (T.C - T.A) * V;
			(T.PaintLayer == 1 ? Visor : (T.ReferenceX.X + (T.ReferenceX.Y - T.ReferenceX.X) * U + (T.ReferenceX.Z - T.ReferenceX.X) * V >= 0 ? Positive : Negative))[Y * Size + X] = FFloat16Color(FLinearColor(Point.X, Point.Y, Point.Z, 1));
		}
	}
	auto MakeMap = [](TArray<FFloat16Color>& Pixels)
	{
		// Extend islands by two texels so material filtering does not leave unpainted UV seams.
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const TArray<FFloat16Color> Previous = Pixels;
			for (int32 Y = 0; Y < Size; ++Y) for (int32 X = 0; X < Size; ++X)
			{
				const int32 Index = Y * Size + X;
				if (Previous[Index].A.GetFloat() > 0.5f) continue;
				const FIntPoint Offsets[] = {FIntPoint(-1, 0), FIntPoint(1, 0), FIntPoint(0, -1), FIntPoint(0, 1)};
				for (const FIntPoint& Offset : Offsets)
				{
					const int32 NX = X + Offset.X, NY = Y + Offset.Y;
					if (NX < 0 || NX >= Size || NY < 0 || NY >= Size) continue;
					const FFloat16Color& Neighbor = Previous[NY * Size + NX];
					if (Neighbor.A.GetFloat() > 0.5f) { Pixels[Index] = Neighbor; break; }
				}
			}
		}
		UTexture2D* Texture = UTexture2D::CreateTransient(Size, Size, PF_FloatRGBA);
		Texture->SRGB = false;
		Texture->Filter = TF_Nearest;
		FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
		FMemory::Memcpy(Mip.BulkData.Lock(LOCK_READ_WRITE), Pixels.GetData(), Pixels.Num() * sizeof(FFloat16Color));
		Mip.BulkData.Unlock();
		Texture->UpdateResource();
		return Texture;
	};
	PositivePositionMap = MakeMap(Positive);
	NegativePositionMap = MakeMap(Negative);
	VisorPositionMap = MakeMap(Visor);
}

void UTerSugetPaintWidget::BeginStroke()
{
	FlushPendingPaint();
	bHasPreviousPoint = false;
}

void UTerSugetPaintWidget::PaintAt(const FVector2D& ScreenUV)
{
	if (!IsValid(Suget)) { Close(false); return; }
	FVector Point, Direction;
	if (!TraceSurface(ScreenUV, Point, Direction))
	{
		BeginStroke();
		return;
	}
	const FVector Start = bHasPreviousPoint ? PreviousPoint : Point;
	PendingSegments.Add({FVector3f(Start), FVector3f(Point)});
	PreviousPoint = Point;
	bHasPreviousPoint = true;
}

void UTerSugetPaintWidget::FlushPendingPaint()
{
	if (PendingSegments.IsEmpty() || !IsValid(DepthCapture)) return;
	DepthCapture->CaptureScene();
	const FTransform MeshTransform = PaintBody->GetComponentTransform();
	FTerSugetPaintGPUParameters Parameters;
	Parameters.CameraPosition = FVector3f(MeshTransform.InverseTransformPosition(DepthCapture->GetComponentLocation()));
	Parameters.CameraForward = FVector3f(MeshTransform.InverseTransformVectorNoScale(DepthCapture->GetForwardVector()) * MeshTransform.GetScale3D());
	Parameters.CameraRight = FVector3f(MeshTransform.InverseTransformVectorNoScale(DepthCapture->GetRightVector()) * MeshTransform.GetScale3D());
	Parameters.CameraUp = FVector3f(MeshTransform.InverseTransformVectorNoScale(DepthCapture->GetUpVector()) * MeshTransform.GetScale3D());
	Parameters.AspectRatio = ViewAspect;
	Parameters.TanHalfFOV = FMath::Tan(FMath::DegreesToRadians(DepthCapture->FOVAngle * 0.5f));
	Parameters.BrushRadius = BrushRadius * MeshTransform.GetScale3D().GetMax();
	Parameters.Color = FVector4f(BrushColor.R, BrushColor.G, BrushColor.B, 1);
	Parameters.Erase = bErase ? 1 : 0;
	for (int32 Start = 0; Start < PendingSegments.Num(); Start += 8)
	{
		Parameters.SegmentCount = FMath::Min(8, PendingSegments.Num() - Start);
		for (uint32 Index = 0; Index < Parameters.SegmentCount; ++Index)
		{
			const FPaintSegment& Segment = PendingSegments[Start + Index];
			Parameters.SurfaceStart[Index] = FVector4f(Segment.A, 0);
			Parameters.SurfaceEnd[Index] = FVector4f(Segment.B, 0);
		}
		const int32 PositiveIndex = PaintTargetIndex * 3, NegativeIndex = PositiveIndex + 1;
		DispatchSugetPaint(PositivePositionMap, PaintComponent->GetPaintTexture(true), DepthTexture, PaintTargets[PositiveIndex], Parameters);
		DispatchSugetPaint(NegativePositionMap, PaintComponent->GetPaintTexture(false), DepthTexture, PaintTargets[NegativeIndex], Parameters);
		DispatchSugetPaint(VisorPositionMap, PaintComponent->GetVisorTexture(), DepthTexture, PaintTargets[PositiveIndex + 2], Parameters);
		PaintComponent->SetPaintTextures(PaintTargets[PositiveIndex], PaintTargets[NegativeIndex]);
		PaintComponent->SetVisorTexture(PaintTargets[PositiveIndex + 2]);
		PaintTargetIndex = 1 - PaintTargetIndex;
	}
	PendingSegments.Reset();
}

void UTerSugetPaintWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
	Super::NativeTick(Geometry, DeltaSeconds);
	if (!IsValid(Suget)) { Close(false); return; }
	UpdateViewportAspect();
	FlushPendingPaint();
}

bool UTerSugetPaintWidget::GetBrushPreview(const FVector2D& ScreenUV, float& OutRadiusUV) const
{
	if (!IsValid(PaintBody) || !IsValid(DepthCapture)) return false;
	FVector Point, Direction;
	if (!TraceSurface(ScreenUV, Point, Direction)) return false;
	const FVector WorldPoint = PaintBody->GetComponentTransform().TransformPosition(Point);
	const double Depth = DepthCapture->GetComponentTransform().InverseTransformPosition(WorldPoint).X;
	if (Depth <= 0) return false;
	const double TanFOV = FMath::Tan(FMath::DegreesToRadians(DepthCapture->FOVAngle * 0.5f));
	// The cursor and GPU pass use this same screen-space radius.
	OutRadiusUV = BrushRadius * PaintBody->GetComponentScale().GetMax() / (2 * Depth * TanFOV);
	return true;
}

void UTerSugetPaintWidget::UpdateHexText()
{
	if (HexText)
	{
		HexText->SetError(FText::GetEmpty());
		HexText->SetText(FText::FromString(TEXT("#") + BrushColor.ToFColorSRGB().ToHex().Left(6)));
	}
}

void UTerSugetPaintWidget::SetBrushColor(const FLinearColor& Color)
{
	FlushPendingPaint();
	BrushColor = Color;
	BrushColor.A = 1;
	FLinearColor HSV = BrushColor.LinearRGBToHSV();
	// Keep the hue available when selecting grey, white or black.
	if (HSV.G == 0 || HSV.B == 0) HSV.R = BrushHSV.R;
	BrushHSV = HSV;
	bErase = false;
	UpdateHexText();
}

void UTerSugetPaintWidget::SetBrushHSV(const FLinearColor& HSV)
{
	FlushPendingPaint();
	BrushHSV = HSV;
	BrushColor = HSVToBrushColor(HSV);
	bErase = false;
	UpdateHexText();
}

TSharedRef<SWidget> UTerSugetPaintWidget::RebuildWidget()
{
	TSharedRef<SVerticalBox> Tools = SNew(SVerticalBox);
	Tools->AddSlot().AutoHeight().Padding(0, 0, 0, 16)[SNew(STextBlock).Text(FText::FromString(TEXT("스게봇 꾸미기"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))];
	Tools->AddSlot().AutoHeight().Padding(0, 0, 0, 16)[SNew(STextBlock).Text(FText::FromString(TEXT("왼쪽 드래그: 그리기\n오른쪽 드래그: 회전\n마우스 휠: 확대 / 축소")))];
	Tools->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(STextBlock).Text(FText::FromString(TEXT("채도 → / 명도 ↑")))];
	Tools->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(160)
		[SNew(SSugetColorCanvas).HSV_Lambda([this]() { return BrushHSV; })
			.OnChanged_Lambda([this](FLinearColor HSV) { SetBrushHSV(HSV); })]];
	Tools->AddSlot().AutoHeight().Padding(0, 8)[SNew(SBox).HeightOverride(22)
		[SNew(SSugetColorCanvas).HueStrip(true).HSV_Lambda([this]() { return BrushHSV; })
			.OnChanged_Lambda([this](FLinearColor HSV) { SetBrushHSV(HSV); })]];
	Tools->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
			[SNew(SColorBlock).Color_Lambda([this]() { return BrushColor; }).Size(FVector2D(30, 24))]
		+ SHorizontalBox::Slot().FillWidth(1)
			[SAssignNew(HexText, SEditableTextBox).HintText(FText::FromString(TEXT("#RRGGBB")))
				.OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type)
				{
					FString Hex = Text.ToString().TrimStartAndEnd();
					Hex.RemoveFromStart(TEXT("#"));
					bool bValid = Hex.Len() == 6;
					for (TCHAR Character : Hex) bValid &= FChar::IsHexDigit(Character);
					if (bValid) SetBrushColor(FLinearColor(FColor::FromHex(Hex)));
					else HexText->SetError(FText::FromString(TEXT("6자리 HEX 색상을 입력해 줘. 예: #FF8800")));
				})]];
	UpdateHexText();
	const FLinearColor Colors[] = {FLinearColor::Red, FLinearColor(1, 0.4f, 0), FLinearColor::Yellow,
		FLinearColor::Green, FLinearColor(0, 0.5f, 1), FLinearColor(0.6f, 0.1f, 1), FLinearColor::White, FLinearColor::Black};
	for (int32 Row = 0; Row < 2; ++Row)
	{
		TSharedRef<SHorizontalBox> Palette = SNew(SHorizontalBox);
		for (int32 Column = 0; Column < 4; ++Column)
		{
			const FLinearColor Color = Colors[Row * 4 + Column];
			Palette->AddSlot().FillWidth(1).Padding(2)[SNew(SButton).ButtonColorAndOpacity(Color)
				.ToolTipText(FText::FromString(TEXT("붓 색상 선택")))
				.OnClicked_Lambda([this, Color]() { SetBrushColor(Color); return FReply::Handled(); })
				[SNew(SBox).HeightOverride(30)]];
		}
		Tools->AddSlot().AutoHeight()[Palette];
	}
	Tools->AddSlot().AutoHeight().Padding(0, 14, 0, 8)[SNew(STextBlock).Text_Lambda([this]()
		{ return FText::FromString(FString::Printf(TEXT("붓 크기: %.1f"), BrushRadius)); })];
	Tools->AddSlot().AutoHeight()[SNew(SSlider).Value_Lambda([this]() { return (BrushRadius - 0.2f) / 2.8f; })
		.OnValueChanged_Lambda([this](float Value) { FlushPendingPaint(); BrushRadius = 0.2f + Value * 2.8f; })];
	Tools->AddSlot().AutoHeight().Padding(0, 14)[SNew(SCheckBox)
		.IsChecked_Lambda([this]() { return bErase ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { FlushPendingPaint(); bErase = State == ECheckBoxState::Checked; })
		[SNew(STextBlock).Text(FText::FromString(TEXT("지우개")))]];
	Tools->AddSlot().AutoHeight().Padding(0, 6)[SNew(SButton).Text(FText::FromString(TEXT("전체 지우기")))
		.OnClicked_Lambda([this]() { PendingSegments.Reset(); bHasPreviousPoint = false; PaintComponent->ClearPaint(); return FReply::Handled(); })];
	Tools->AddSlot().AutoHeight().Padding(0, 6)[SNew(SButton).Text(FText::FromString(TEXT("저장하고 적용")))
		.OnClicked_Lambda([this]() { Close(true); return FReply::Handled(); })];
	Tools->AddSlot().AutoHeight().Padding(0, 6)[SNew(SButton).Text(FText::FromString(TEXT("취소")))
		.OnClicked_Lambda([this]() { Close(false); return FReply::Handled(); })];
	Tools->AddSlot().AutoHeight().Padding(0, 10)[SAssignNew(StatusText, STextBlock).AutoWrapText(true)];
	return SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SSugetPaintViewport).Painter(this)]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Fill).Padding(24)
			[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.025f, 0.035f, 0.05f, 0.92f)).Padding(16)
				[SNew(SBox).WidthOverride(240)[SNew(SScrollBox) + SScrollBox::Slot()[Tools]]]];
}

void UTerSugetPaintWidget::Close(bool bSave)
{
	if (bSave) FlushPendingPaint();
	else PendingSegments.Reset();
	if (bSave && !PaintComponent->SavePaint())
	{
		if (StatusText) StatusText->SetText(FText::FromString(TEXT("저장하지 못했어. 다시 시도해 줘.")));
		return;
	}
	bCommitted = bSave;
	ShutdownPainter();
	RemoveFromParent();
}

FReply UTerSugetPaintWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape) { Close(false); return FReply::Handled(); }
	return Super::NativeOnKeyDown(Geometry, Event);
}

void UTerSugetPaintWidget::CleanupPainterScene()
{
	if (APlayerController* Player = GetOwningPlayer(); Player && bOwnsCamera)
	{
		if (Player->GetViewTarget() == PaintCamera && OriginalViewTarget.IsValid()) Player->SetViewTarget(OriginalViewTarget.Get());
		Player->bAutoManageActiveCameraTarget = bOriginalAutoManageCamera;
	}
	bOwnsCamera = false;
	if (IsValid(PaintCamera)) PaintCamera->Destroy();
	if (bActorFrozen)
	{
		if (IsValid(Suget)) Suget->SetActorTickEnabled(bOriginalActorTick);
		for (const FComponentTickState& State : ComponentTicks)
			if (State.Component.IsValid()) State.Component->SetComponentTickEnabled(State.bEnabled);
		if (IsValid(PaintBody))
		{
			PaintBody->bPauseAnims = bOriginalPauseAnims;
			PaintBody->SetForcedLOD(OriginalForcedLOD);
		}
		ComponentTicks.Reset();
		bActorFrozen = false;
	}
	PaintCamera = nullptr;
	PaintBody = nullptr;
	PaintVisor = nullptr;
	DepthCapture = nullptr;
}

void UTerSugetPaintWidget::ActivatePainterInput()
{
	if (bOwnsInputMode) return;
	if (APlayerController* Player = GetOwningPlayer())
	{
		bOriginalShowMouseCursor = Player->bShowMouseCursor;
		Player->SetIgnoreMoveInput(true);
		Player->SetIgnoreLookInput(true);
		Player->bShowMouseCursor = true;
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(TakeWidget());
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Player->SetInputMode(InputMode);
		bOwnsInputMode = true;
	}
}

void UTerSugetPaintWidget::ShutdownPainter()
{
	if (bPainterShutdown) return;
	bPainterShutdown = true;
	PendingSegments.Reset();
	if (!bCommitted && bHasPaintBaseline && IsValid(PaintComponent))
	{
		PaintComponent->GetPixels(true) = OriginalPositive;
		PaintComponent->GetPixels(false) = OriginalNegative;
		PaintComponent->GetVisorPixels() = OriginalVisor;
		PaintComponent->UploadPaint();
	}
	CleanupPainterScene();
	if (APlayerController* Player = GetOwningPlayer(); Player && bOwnsInputMode)
	{
		Player->SetInputMode(FInputModeGameOnly());
		Player->bShowMouseCursor = bOriginalShowMouseCursor;
		Player->SetIgnoreMoveInput(false);
		Player->SetIgnoreLookInput(false);
	}
	bOwnsInputMode = false;
}

void UTerSugetPaintWidget::NativeDestruct()
{
	ShutdownPainter();
	Super::NativeDestruct();
}
