// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapImport/MapImageProcessor.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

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
