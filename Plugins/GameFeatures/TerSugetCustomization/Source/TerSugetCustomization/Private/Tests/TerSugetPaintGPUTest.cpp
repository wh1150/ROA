#include "TerSugetPaintGPU.h"
#include "Suget/TerSuget.h"
#include "Suget/TerSugetFaceComponent.h"
#include "Suget/TerSugetFaceLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Suget/Customization/TerSugetPaintComponent.h"
#include "Companion/Customization/TerSugetPaintWidget.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Math/Float16Color.h"
#include "Misc/AutomationTest.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetPaintGPUTest, "Ter.SugetPaint.GPUProjection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSugetPaintGPUTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Editor) World = Context.World();
	if (!TestNotNull(TEXT("Editor render world exists"), World)) return false;
	constexpr int32 Size = 16;
	TStrongObjectPtr<UTexture2D> Positions(UTexture2D::CreateTransient(Size, Size, PF_FloatRGBA));
	TStrongObjectPtr<UTexture2D> Previous(UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8));
	TArray<FFloat16Color> PositionPixels;
	for (int32 Y = 0; Y < Size; ++Y) for (int32 X = 0; X < Size; ++X)
	{
		const float Depth = X == 8 && Y == 8 ? 2.0f : (X == 9 && Y == 7 ? 1.35f : 1.0f);
		const float Valid = X == 7 && Y == 7 ? 0.0f : 1.0f;
		PositionPixels.Add(FFloat16Color(FLinearColor(Depth,
			((X + 0.5f) / Size * 2 - 1) * Depth, (1 - (Y + 0.5f) / Size * 2) * Depth, Valid)));
	}
	Positions->SRGB = false;
	FTexture2DMipMap& PositionMip = Positions->GetPlatformData()->Mips[0];
	FMemory::Memcpy(PositionMip.BulkData.Lock(LOCK_READ_WRITE), PositionPixels.GetData(), PositionPixels.Num() * sizeof(FFloat16Color));
	PositionMip.BulkData.Unlock();
	Positions->UpdateResource();
	TArray<FColor> Blue;
	Blue.Init(FColor::Blue, Size * Size);
	Previous->SRGB = true;
	FTexture2DMipMap& PreviousMip = Previous->GetPlatformData()->Mips[0];
	FMemory::Memcpy(PreviousMip.BulkData.Lock(LOCK_READ_WRITE), Blue.GetData(), Blue.Num() * sizeof(FColor));
	PreviousMip.BulkData.Unlock();
	Previous->UpdateResource();
	TStrongObjectPtr<UTextureRenderTarget2D> Depth(NewObject<UTextureRenderTarget2D>());
	Depth->InitCustomFormat(Size, Size, PF_R32_FLOAT, true);
	UKismetRenderingLibrary::ClearRenderTarget2D(World, Depth.Get(), FLinearColor(1.35f, 0, 0, 1));
	TStrongObjectPtr<UTextureRenderTarget2D> Painted(NewObject<UTextureRenderTarget2D>());
	TStrongObjectPtr<UTextureRenderTarget2D> Erased(NewObject<UTextureRenderTarget2D>());
	for (UTextureRenderTarget2D* Target : {Painted.Get(), Erased.Get()})
	{
		Target->bCanCreateUAV = true;
		Target->InitCustomFormat(Size, Size, PF_FloatRGBA, true);
	}
	FTerSugetPaintGPUParameters Brush;
	Brush.CameraPosition = FVector3f::ZeroVector;
	Brush.CameraForward = FVector3f(1, 0, 0);
	Brush.CameraRight = FVector3f(0, 1, 0);
	Brush.CameraUp = FVector3f(0, 0, 1);
	Brush.SurfaceStart[0] = FVector4f(1, -0.5f, 0, 0);
	Brush.SurfaceEnd[0] = FVector4f(1, 0.5f, 0, 0);
	Brush.SegmentCount = 1;
	Brush.BrushRadius = 0.28f;
	Brush.Color = FVector4f(1, 0, 0, 1);
	DispatchSugetPaint(Positions.Get(), Previous.Get(), Depth.Get(), Painted.Get(), Brush);
	TArray<FColor> Pixels;
	if (!TestTrue(TEXT("GPU painted texture readback succeeds"), Painted->GameThread_GetRenderTargetResource()->ReadPixels(Pixels))) return false;
	TestEqual(TEXT("Visible point inside brush turns red"), Pixels[7 * Size + 8], FColor::Red);
	TestEqual(TEXT("Occluded point stays blue"), Pixels[8 * Size + 8], FColor::Blue);
	TestEqual(TEXT("Point outside brush stays blue"), Pixels[0], FColor::Blue);
	TestEqual(TEXT("UV without a body surface stays blue"), Pixels[7 * Size + 7], FColor::Blue);
	TestEqual(TEXT("Grazing surface inside screen circle but outside physical brush stays blue"), Pixels[7 * Size + 9], FColor::Blue);
	Brush.AspectRatio = 2;
	DispatchSugetPaint(Positions.Get(), Previous.Get(), Depth.Get(), Painted.Get(), Brush);
	Painted->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
	TestEqual(TEXT("Wide viewport preserves circular brush coverage"), Pixels[7 * Size + 8], FColor::Red);
	TestEqual(TEXT("Wide viewport still rejects occluded surface"), Pixels[8 * Size + 8], FColor::Blue);
	Brush.Erase = 1;
	DispatchSugetPaint(Positions.Get(), Painted.Get(), Depth.Get(), Erased.Get(), Brush);
	if (!TestTrue(TEXT("GPU erase readback succeeds"), Erased->GameThread_GetRenderTargetResource()->ReadPixels(Pixels))) return false;
	TestEqual(TEXT("Eraser removes visible painted alpha"), Pixels[7 * Size + 8].A, uint8(0));
	TestEqual(TEXT("Eraser preserves occluded alpha"), Pixels[8 * Size + 8].A, uint8(255));
	TestEqual(TEXT("Eraser preserves outside colour"), Pixels[0], FColor::Blue);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetPaintSurfaceTest, "Ter.SugetPaint.ActualMesh",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSugetPaintSurfaceTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Editor) World = Context.World();
	if (!TestNotNull(TEXT("Editor world exists"), World)) return false;
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.ObjectFlags |= RF_Transient;
	UClass* SugetClass = LoadClass<ATerSuget>(nullptr, TEXT("/Game/Ter/Suget/BP_SugetBot.BP_SugetBot_C"));
	if (!TestNotNull(TEXT("Actual Suget Blueprint class exists"), SugetClass)) return false;
	ATerSuget* Suget = World->SpawnActor<ATerSuget>(SugetClass, SpawnParameters);
	UTerSugetPaintComponent* Paint = Suget->FindComponentByClass<UTerSugetPaintComponent>();
	Suget->SetActorLocation(FVector(0, 0, 100000));
	Paint->ApplyToMesh(Suget->GetSugetMesh());
	UTerSugetFaceComponent* Face = Suget->FindComponentByClass<UTerSugetFaceComponent>();
	if (Face) TestTrue(TEXT("Actual face material initializes with paint support"), Face->InitializeFace());
	const bool bActorTickBefore = Suget->IsActorTickEnabled();
	const bool bMeshTickBefore = Suget->GetSugetMesh()->IsComponentTickEnabled();
	const bool bPausedBefore = Suget->GetSugetMesh()->bPauseAnims;
	const int32 ForcedLODBefore = Suget->GetSugetMesh()->GetForcedLOD();
	UClass* PainterClass = LoadClass<UTerSugetPaintWidget>(nullptr,
		TEXT("/TerSugetCustomization/UI/WBP_SugetPaint.WBP_SugetPaint_C"));
	if (!TestNotNull(TEXT("Configured painter Blueprint class exists"), PainterClass))
	{
		Suget->Destroy();
		return false;
	}
	TStrongObjectPtr<UTerSugetPaintWidget> Painter(NewObject<UTerSugetPaintWidget>(World, PainterClass));
	if (!TestTrue(TEXT("Actual skeletal mesh painter initializes"), Painter->InitializePainter(Suget)))
	{
		Suget->Destroy();
		return false;
	}
	TestEqual(TEXT("Drawing uses the actual game body"), Painter->PaintBody.Get(), Suget->GetSugetMesh());
	TestFalse(TEXT("Companion movement ticks are frozen"), Suget->IsActorTickEnabled());
	TestTrue(TEXT("Current skeletal pose is paused"), Suget->GetSugetMesh()->bPauseAnims);
	TestEqual(TEXT("Only depth is captured offscreen"), Painter->DepthCapture->CaptureSource, SCS_SceneDepth);
	TestFalse(TEXT("Depth capture does not render continuously"), Painter->DepthCapture->bCaptureEveryFrame);
	TestNotNull(TEXT("Drawing has a real view-target camera"), Painter->PaintCamera.Get());
	// First validate the independent body layer on the back, then paint the front visor.
	const float YawBefore = Painter->Yaw, PitchBefore = Painter->Pitch;
	Painter->Orbit(FVector2D(10, 10));
	TestEqual(TEXT("Right drag reverses horizontal orbit only"), Painter->Yaw, YawBefore + 4);
	TestEqual(TEXT("Vertical orbit keeps its original direction"), Painter->Pitch, PitchBefore + 4);
	Painter->Orbit(FVector2D(-10, -10));
	TestFalse(TEXT("Depth capture disables lighting"), Painter->DepthCapture->ShowFlags.Lighting);
	TestFalse(TEXT("Depth capture disables GI"), Painter->DepthCapture->ShowFlags.GlobalIllumination);
	TestFalse(TEXT("Depth capture disables post processing"), Painter->DepthCapture->ShowFlags.PostProcessing);
	Painter->Orbit(FVector2D(450, 0));
	FlushRenderingCommands();
	float RadiusUV = 0;
	TestTrue(TEXT("Cursor hits actual paintable body"), Painter->GetBrushPreview(FVector2D(0.65, 0.35), RadiusUV));
	TArray<FLinearColor> DepthPixels;
	if (Painter->DepthTexture->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(DepthPixels, FReadSurfaceDataFlags(RCM_MinMax)))
	{
		FVector Point, Direction;
		Painter->TraceSurface(FVector2D(0.65, 0.35), Point, Direction);
		const FVector WorldPoint = Painter->PaintBody->GetComponentTransform().TransformPosition(Point);
		const double ExpectedDepth = Painter->DepthCapture->GetComponentTransform().InverseTransformPosition(WorldPoint).X;
		AddInfo(FString::Printf(TEXT("Depth: capture %.4f, ray %.4f"), DepthPixels[358 * 1024 + 665].R, ExpectedDepth));
	}
	const double StrokeStartedAt = FPlatformTime::Seconds();
	Painter->PaintAt(FVector2D(0.65, 0.35));
	Painter->PaintAt(FVector2D(0.65, 0.65));
	Painter->FlushPendingPaint();
	AddInfo(FString::Printf(TEXT("Actual mesh stroke CPU enqueue: %.3f ms"), (FPlatformTime::Seconds() - StrokeStartedAt) * 1000));
	TArray<FColor> Positive, Negative;
	UTextureRenderTarget2D* PositiveTarget = Cast<UTextureRenderTarget2D>(Paint->GetPaintTexture(true));
	UTextureRenderTarget2D* NegativeTarget = Cast<UTextureRenderTarget2D>(Paint->GetPaintTexture(false));
	const bool bRead = PositiveTarget->GameThread_GetRenderTargetResource()->ReadPixels(Positive) &&
		NegativeTarget->GameThread_GetRenderTargetResource()->ReadPixels(Negative);
	TestTrue(TEXT("Full resolution GPU paint readback succeeds"), bRead);
	int32 PaintedPixels = 0;
	for (const FColor& Pixel : Positive) PaintedPixels += Pixel.A > 0;
	for (const FColor& Pixel : Negative) PaintedPixels += Pixel.A > 0;
	TestTrue(TEXT("Real scene depth permits visible paint"), PaintedPixels > 100);
	TestTrue(TEXT("Stroke leaves most of the body unchanged"), PaintedPixels < UTerSugetPaintComponent::TextureSize * UTerSugetPaintComponent::TextureSize / 4);
	AddInfo(FString::Printf(TEXT("Actual mesh stroke: %d painted texels"), PaintedPixels));
	// Reproduce a single dab near the silhouette and check the physical footprint.
	Paint->ClearPaint();
	FVector2D EdgeUV(0.5, 0.5);
	FVector EdgePoint, Direction;
	for (double X = 0.5; X < 0.95; X += 0.005)
		if (Painter->TraceSurface(FVector2D(X, 0.5), EdgePoint, Direction)) EdgeUV.X = X;
	EdgeUV.X -= 0.01;
	TestTrue(TEXT("Silhouette brush point hits the real body"), Painter->TraceSurface(EdgeUV, EdgePoint, Direction));
	Painter->BeginStroke();
	Painter->PaintAt(EdgeUV);
	Painter->FlushPendingPaint();
	Cast<UTextureRenderTarget2D>(Paint->GetPaintTexture(true))->GameThread_GetRenderTargetResource()->ReadPixels(Positive);
	Cast<UTextureRenderTarget2D>(Paint->GetPaintTexture(false))->GameThread_GetRenderTargetResource()->ReadPixels(Negative);
	int32 EdgePainted = 0, OutsideRadius = 0;
	for (bool bPositive : {true, false})
	{
		const TArray<FColor>& Pixels = bPositive ? Positive : Negative;
		UTexture2D* Map = bPositive ? Painter->PositivePositionMap.Get() : Painter->NegativePositionMap.Get();
		const FFloat16Color* Positions = static_cast<const FFloat16Color*>(Map->GetPlatformData()->Mips[0].BulkData.LockReadOnly());
		for (int32 Index = 0; Index < Pixels.Num(); ++Index)
		{
			if (Pixels[Index].A == 0) continue;
			++EdgePainted;
			const FLinearColor P = Positions[Index].GetFloats();
			OutsideRadius += FVector::Distance(FVector(P.R, P.G, P.B), EdgePoint) > Painter->BrushRadius * 1.1;
		}
		Map->GetPlatformData()->Mips[0].BulkData.Unlock();
	}
	TestTrue(TEXT("Silhouette dab paints visible texels"), EdgePainted > 10);
	TestEqual(TEXT("Silhouette dab never stretches beyond the physical brush"), OutsideRadius, 0);
	AddInfo(FString::Printf(TEXT("Silhouette dab: %d texels, %d outside brush radius"), EdgePainted, OutsideRadius));
	// Visor paint must be independent of body UVs and cover the expression.
	Painter->Orbit(FVector2D(-450, 0));
	FlushRenderingCommands();
	TestNotNull(TEXT("Separate visor mesh is previewed"), Painter->PaintVisor.Get());
	const FVector2D VisorPoint(0.38, 0.53);
	TestTrue(TEXT("Cursor can paint the front visor"), Painter->GetBrushPreview(VisorPoint, RadiusUV));
	Painter->BeginStroke();
	Painter->PaintAt(VisorPoint);
	Painter->FlushPendingPaint();
	TArray<FColor> VisorPixels;
	UTextureRenderTarget2D* VisorTarget = Cast<UTextureRenderTarget2D>(Paint->GetVisorTexture());
	TestTrue(TEXT("Visor GPU readback succeeds"), VisorTarget && VisorTarget->GameThread_GetRenderTargetResource()->ReadPixels(VisorPixels));
	int32 VisorPainted = 0;
	for (const FColor& Pixel : VisorPixels) VisorPainted += Pixel.A > 0;
	TestTrue(TEXT("Brush paints actual visor texels"), VisorPainted > 20);
	AddInfo(FString::Printf(TEXT("Visor stroke: %d texels"), VisorPainted));
	if (Face && Face->GetFaceMaterial())
	{
		TestEqual(TEXT("Expression material uses paint-aware parent"), Face->GetFaceMaterial()->Parent.Get(), Paint->GetVisorMaterial(Face->PoseLibrary ? Face->PoseLibrary->AtlasMaterial.Get() : nullptr));
		TestEqual(TEXT("Gameplay face receives the live visor texture"), Face->GetFaceMaterial()->K2_GetTextureParameterValue(TEXT("PaintVisor")), Paint->GetVisorTexture());
		UMaterialInstanceDynamic* Before = Face->GetFaceMaterial();
		Face->InitializeFace();
		TestEqual(TEXT("Face updates keep the paint material instance"), Face->GetFaceMaterial(), Before);
	}
	TArray<FColor> BodyAfter;
	Cast<UTextureRenderTarget2D>(Paint->GetPaintTexture(true))->GameThread_GetRenderTargetResource()->ReadPixels(BodyAfter);
	TestTrue(TEXT("Painting visor does not change positive body pixels"), BodyAfter == Positive);
	Cast<UTextureRenderTarget2D>(Paint->GetPaintTexture(false))->GameThread_GetRenderTargetResource()->ReadPixels(BodyAfter);
	TestTrue(TEXT("Painting visor does not change negative body pixels"), BodyAfter == Negative);
	Painter->bErase = true;
	Painter->BeginStroke();
	Painter->PaintAt(VisorPoint);
	Painter->FlushPendingPaint();
	VisorTarget = Cast<UTextureRenderTarget2D>(Paint->GetVisorTexture());
	VisorTarget->GameThread_GetRenderTargetResource()->ReadPixels(VisorPixels);
	int32 Remaining = 0;
	for (const FColor& Pixel : VisorPixels) Remaining += Pixel.A > 128;
	TestEqual(TEXT("Visor eraser reveals the expression again"), Remaining, 0);
	// Cancel restores the original pixels without writing the user's cosmetic save slot.
	Painter->ShutdownPainter();
	Painter->NativeDestruct(); // Feature removal and Slate teardown may both request cleanup.
	TestEqual(TEXT("Closing restores companion tick state"), Suget->IsActorTickEnabled(), bActorTickBefore);
	TestEqual(TEXT("Closing restores mesh tick state"), Suget->GetSugetMesh()->IsComponentTickEnabled(), bMeshTickBefore);
	TestEqual(TEXT("Closing restores animation pause state"), bool(Suget->GetSugetMesh()->bPauseAnims), bPausedBefore);
	TestEqual(TEXT("Closing restores mesh LOD state"), Suget->GetSugetMesh()->GetForcedLOD(), ForcedLODBefore);
	TestTrue(TEXT("Cancel restores visor baseline texture"), Cast<UTexture2D>(Paint->GetVisorTexture()) != nullptr);
	TestTrue(TEXT("Cancel restores CPU baseline texture"), Cast<UTexture2D>(Paint->GetPaintTexture(true)) != nullptr);
	Suget->Destroy();
	FlushRenderingCommands();
	return true;
}
#endif
