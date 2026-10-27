// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapImport/MapImageProcessor.h"
#include "MapImport/MapRoadCenterlines.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMapRoadCenterlineTest,
	"Ter.MapImport.Roads.CenterlinesAndImageOrientation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMapRoadCenterlineTest::RunTest(const FString& Parameters)
{
	TArray<FColor> Pixels;
	Pixels.Init(FColor::Blue, 32*24);
	for (int32 Y = 3; Y < 20; ++Y)
	{
		for (int32 X = 4; X < 9; ++X) { Pixels[Y*32+X] = FColor::Green; }
	}
	const auto Paths = FMapRoadCenterlines::Extract(Pixels, FIntPoint(32,24), 100., 300., 2.);
	TestEqual(TEXT("A solid road strip creates one centerline, not two boundary splines"), Paths.Num(), 1);
	if (Paths.Num() == 1)
	{
		TestTrue(TEXT("Road has at least two control points"), Paths[0].Points.Num() >= 2);
		for (int32 I = 0; I < Paths[0].Points.Num(); ++I)
		{
			TestTrue(TEXT("Left-hand image road lies on the +X side of the generator"), Paths[0].Points[I].X > 0.);
			TestTrue(TEXT("Centerline stays inside the road rather than on its boundary"),
				FMath::IsNearlyEqual(Paths[0].Points[I].X, 950., 100.));
			TestTrue(TEXT("Width is approximately the five-pixel road width"),
				FMath::IsNearlyEqual(Paths[0].Widths[I], 500.f, 100.f));
		}
	}
	TestTrue(TEXT("Short spur filter rejects the strip when its required length is too large"),
		FMapRoadCenterlines::Extract(Pixels, FIntPoint(32,24), 100., 10000., 2.).IsEmpty());
	Pixels.Init(FColor::Blue, 32*24);
	TestTrue(TEXT("A mask without roads produces no road actors"),
		FMapRoadCenterlines::Extract(Pixels, FIntPoint(32,24), 100., 0., 2.).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMapImageProcessorTest,
	"Ter.MapImport.ImageProcessor.ExtractsBuildingAndRoadPolygons",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMapImageProcessorTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	const FIntPoint ImageSize(6, 6);
	TArray<FColor> Pixels;
	Pixels.Init(FColor::Blue, ImageSize.X * ImageSize.Y);

	auto SetPixel = [&Pixels, ImageSize](const int32 X, const int32 Y, const FColor Color)
	{
		Pixels[Y * ImageSize.X + X] = Color;
	};

	SetPixel(1, 1, FColor(240, 10, 10));
	SetPixel(2, 1, FColor(240, 10, 10));
	SetPixel(1, 2, FColor(240, 10, 10));
	SetPixel(2, 2, FColor(240, 10, 10));
	SetPixel(4, 1, FColor(10, 240, 10));
	SetPixel(4, 2, FColor(10, 240, 10));
	SetPixel(4, 3, FColor(10, 240, 10));

	FMapImageProcessOptions Options;
	Options.MinimumRegionArea = 1;
	Options.SimplificationTolerance = 0.0;

	FMapImageProcessResult Result;
	FString Error;
	TestTrue(TEXT("Processing succeeds"), FMapImageProcessor::ProcessPixels(Pixels, ImageSize, Options, Result, Error));
	TestTrue(TEXT("No processing error"), Error.IsEmpty());
	TestEqual(TEXT("Image size is preserved"), Result.ImageSize, ImageSize);
	TestEqual(TEXT("One building and one road polygon are extracted"), Result.Polygons.Num(), 2);

	if (Result.Polygons.Num() == 2)
	{
		TestTrue(TEXT("Building type is preserved"), Result.Polygons[0].Type == EMapImageRegionType::Building);
		TestEqual(TEXT("Building pixel area is preserved"), Result.Polygons[0].PixelArea, 4);
		TestTrue(TEXT("Road type is preserved"), Result.Polygons[1].Type == EMapImageRegionType::Road);
		TestEqual(TEXT("Road pixel area is preserved"), Result.Polygons[1].PixelArea, 3);
		TestTrue(TEXT("Image Y is converted to upward Map Space"), Result.Polygons[0].Points.Contains(FVector2D(1.0, 5.0)));
	}

	return true;
}

#endif
