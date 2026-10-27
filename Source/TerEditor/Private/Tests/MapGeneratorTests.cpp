// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapImport/MapGenerater.h"
#include "Map/MapRoadSpline.h"
#include "EngineUtils.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/SplineComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
#include "Editor.h"
#include "Editor/TransBuffer.h"
#include "EditorValidatorSubsystem.h"
#include "Map/MapBuilding.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#include "PCGNode.h"
#include "PCGSubsystem.h"
#include "UObject/UnrealType.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/SavePackage.h"
#include "UObject/Package.h"

struct FMapGeneratorTestAccess
{
	static void Configure(AMapGenerater* Generator)
	{
		TArray<FColor> Pixels;
		Pixels.Init(FColor::Blue, 36);
		Pixels[7] = Pixels[8] = Pixels[13] = Pixels[14] = FColor::Red;
		Generator->MaskTexture = NewObject<UTexture2D>(Generator);
		Generator->MaskTexture->Source.Init(6, 6, 1, 1, TSF_BGRA8, reinterpret_cast<const uint8*>(Pixels.GetData()));
		Generator->MinimumRegionArea = 1;
		Generator->SimplificationTolerance = 0.0;
	}
	static USplineComponent* Spline(AMapGenerater* Generator) { return Generator->PreviewSplines[0]; }
	static void SetScale(AMapGenerater* Generator, double Scale) { Generator->WorldUnitsPerPixel = Scale; }
	static double Scale(AMapGenerater* Generator) { return Generator->AppliedWorldUnitsPerPixel; }
	static AMapBuilding* Building(AMapGenerater* Generator) { return Generator->GeneratedBuildings[0]; }
	static int32 BuildingCount(AMapGenerater* Generator) { return Generator->GeneratedBuildings.Num(); }
	static void InvalidCalibration(AMapGenerater* Generator) { Generator->CalibrationPixelB = Generator->CalibrationPixelA; }
	static void NoTexture(AMapGenerater* Generator) { Generator->MaskTexture = nullptr; }
	static void ConfigurePlacement(AMapGenerater* Generator)
	{
		Generator->PlacementMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		Generator->PlacementSpacingMeters = 0.2;
	}
	static UPCGComponent* PCG(AMapGenerater* Generator) { return Generator->PlacementComponent; }
	static UPCGGraph* Graph(AMapGenerater* Generator) { return Generator->PlacementGraph; }
	static void ConfigureActorPlacement(AMapGenerater* Generator)
	{
		Generator->PlacementMesh = nullptr;
		Generator->PlacementActorClass = AStaticMeshActor::StaticClass();
	}
	static void ConfigureSettlement(AMapGenerater* Generator)
	{
		TArray<FColor> Pixels;
		Pixels.Init(FColor::Blue, 48*48);
		for (int32 Y = 8; Y < 22; ++Y)
		{
			for (int32 X = 8; X < 22; ++X) { Pixels[Y*48+X] = FColor::Red; }
		}
		for (int32 Y = 2; Y < 46; ++Y)
		{
			for (int32 X = 32; X < 37; ++X) { Pixels[Y*48+X] = FColor::Green; }
		}
		Generator->MaskTexture->Source.Init(48,48,1,1,TSF_BGRA8,reinterpret_cast<const uint8*>(Pixels.GetData()));
		Generator->WorldUnitsPerPixel = 100.;
		const TSoftObjectPtr<UStaticMesh> Cube(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube")));
		Generator->SlumMeshes = {Cube};
		Generator->DetailMeshes = {Cube};
		Generator->RoadMeshes = {Cube};
	}
	static UPCGComponent* SettlementPCG(AMapGenerater* Generator) { return Generator->SettlementComponent; }
	static AActor* Target(AMapGenerater* Generator) { return Generator->SettlementTarget; }
};

namespace MapGeneratorTests
{
	// Preserve the user's undo history when this test is run in an interactive editor.
	struct FScopedTransactions
	{
		TStrongObjectPtr<UTransactor> Previous;
		TStrongObjectPtr<UTransBuffer> Buffer;
		FScopedTransactions() : Previous(GEditor->Trans), Buffer(NewObject<UTransBuffer>())
		{
			Buffer->Initialize(16 * 1024 * 1024);
			GEditor->Trans = Buffer.Get();
		}
		~FScopedTransactions() { GEditor->Trans = Previous.Get(); }
	};

	UWorld* CreateWorld()
	{
		const UWorld::InitializationValues Values = UWorld::InitializationValues()
			.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, NAME_None, nullptr, true,
			ERHIFeatureLevel::Num, &Values);
		GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
		return World;
	}

	void DestroyWorld(UWorld* World)
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	}

	int32 CountInstances(AMapGenerater* Generator)
	{
		TArray<UInstancedStaticMeshComponent*> Components;
		Generator->GetComponents(Components);
		int32 Count = 0;
		for (const UInstancedStaticMeshComponent* Component : Components)
		{
			Count += Component->GetInstanceCount();
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMapGeneratorScaleTest,
	"Ter.MapImport.Generator.CalibrationAndEditableScale",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMapGeneratorScaleTest::RunTest(const FString& Parameters)
{
	MapGeneratorTests::FScopedTransactions Transactions;
	UWorld* World = MapGeneratorTests::CreateWorld();
	AMapGenerater* Generator = World->SpawnActor<AMapGenerater>();
	FMapGeneratorTestAccess::Configure(Generator);
	Generator->ProcessImage();
	TestEqual(TEXT("Image produces one contour"), Generator->GetProcessedResult().Polygons.Num(), 1);
	if (Generator->GetProcessedResult().Polygons.IsEmpty())
	{
		MapGeneratorTests::DestroyWorld(World);
		return false;
	}
	USplineComponent* Spline = FMapGeneratorTestAccess::Spline(Generator);
	TestFalse(TEXT("Editable spline is not transient"), Spline->HasAnyFlags(RF_Transient));
	TestTrue(TEXT("Contour length uses cm/pixel"), FMath::IsNearlyEqual(Spline->GetSplineLength(), 80.0));
	Generator->GenerateBuildings();
	TestEqual(TEXT("One building generated"), FMapGeneratorTestAccess::BuildingCount(Generator), 1);
	AMapBuilding* Building = FMapGeneratorTestAccess::Building(Generator);
	const FVector OriginalBuildingLocation = Building->GetActorLocation();
	TestTrue(TEXT("Top-left image building stays top-left in the +Y-up top view"),
		OriginalBuildingLocation.Equals(FVector(10.0, 10.0, 0.0)));
	const FVector OriginalPoint = Spline->GetLocationAtSplinePoint(0, ESplineCoordinateSpace::Local);
	const FVector2D ImageCenter(3.0, 3.0);
	const FVector2D ImagePoint = Generator->GetProcessedResult().Polygons[0].Points[0];
	TestTrue(TEXT("Spline uses the same unmirrored image-to-map conversion as buildings"),
		OriginalPoint.Equals(FVector((ImageCenter.X - ImagePoint.X) * 10.0,
			(ImagePoint.Y - ImageCenter.Y) * 10.0, 10.0)));
	const FVector EditedPoint = OriginalPoint + FVector(-5.0, 0.0, 0.0);
	Spline->SetLocationAtSplinePoint(0, EditedPoint, ESplineCoordinateSpace::Local);
	FMapGeneratorTestAccess::SetScale(Generator, 20.0);
	Generator->ApplyScale();
	const FVector ScaledPoint = Spline->GetLocationAtSplinePoint(0, ESplineCoordinateSpace::Local);
	TestTrue(TEXT("Manual XY edit survives rescale"), FMath::IsNearlyEqual(ScaledPoint.X, EditedPoint.X * 2.0));
	TestTrue(TEXT("Preview Z is not scaled"), FMath::IsNearlyEqual(ScaledPoint.Z, EditedPoint.Z));
	TestTrue(TEXT("Existing building is reused"), FMapGeneratorTestAccess::Building(Generator) == Building);
	TestTrue(TEXT("Building position is rescaled"), Building->GetActorLocation().Equals(OriginalBuildingLocation * FVector(2, 2, 1)));
	TestTrue(TEXT("Scale update is undoable"), GEditor->UndoTransaction());
	TestTrue(TEXT("Undo restores edited spline coordinates"), Spline->GetLocationAtSplinePoint(0,
		ESplineCoordinateSpace::Local).Equals(EditedPoint));
	TestTrue(TEXT("Undo restores building location"), Building->GetActorLocation().Equals(OriginalBuildingLocation));
	TestTrue(TEXT("Scale update is redoable"), GEditor->RedoTransaction());
	TestTrue(TEXT("Redo restores scaled spline coordinates"), Spline->GetLocationAtSplinePoint(0,
		ESplineCoordinateSpace::Local).Equals(ScaledPoint));
	Generator->GenerateBuildings();
	TestEqual(TEXT("Regeneration does not duplicate buildings"), FMapGeneratorTestAccess::BuildingCount(Generator), 1);
	Generator->CalibrateScale();
	TestTrue(TEXT("100 pixels spanning 10 meters gives 10 cm/pixel"), FMath::IsNearlyEqual(FMapGeneratorTestAccess::Scale(Generator), 10.0));
	FMapGeneratorTestAccess::InvalidCalibration(Generator);
	Generator->CalibrateScale();
	TestTrue(TEXT("Invalid calibration does not change the applied scale"), FMath::IsNearlyEqual(FMapGeneratorTestAccess::Scale(Generator), 10.0));
	FMapGeneratorTestAccess::NoTexture(Generator);
	Generator->ProcessImage();
	TestTrue(TEXT("Failed import preserves editable spline"), FMapGeneratorTestAccess::Spline(Generator) == Spline);
	const FProperty* ResultProperty = FindFProperty<FProperty>(AMapGenerater::StaticClass(), TEXT("ProcessedResult"));
	TestTrue(TEXT("Geometry result is serializable"), ResultProperty && !ResultProperty->HasAnyPropertyFlags(CPF_Transient));
	AMapGenerater* Copy = DuplicateObject<AMapGenerater>(Generator, World->PersistentLevel);
	TestTrue(TEXT("Actor duplication copies editable splines independently"), FMapGeneratorTestAccess::Spline(Copy) != Spline);
	TestTrue(TEXT("Spline edit survives duplication"), FMapGeneratorTestAccess::Spline(Copy)->GetLocationAtSplinePoint(0,
		ESplineCoordinateSpace::Local).Equals(Spline->GetLocationAtSplinePoint(0, ESplineCoordinateSpace::Local)));
	Generator->ClearGeneratedBuildings();
	TestEqual(TEXT("Clear removes tracked buildings"), FMapGeneratorTestAccess::BuildingCount(Generator), 0);
	MapGeneratorTests::DestroyWorld(World);
	return true;
}

class FMapGeneratorPlacementCommand : public IAutomationLatentCommand
{
public:
	FMapGeneratorPlacementCommand(FAutomationTestBase* InTest, UWorld* InWorld, AMapGenerater* InGenerator)
		: Test(InTest), World(InWorld), Generator(InGenerator), StartTime(FPlatformTime::Seconds()) {}

	virtual bool Update() override
	{
		World->GetSubsystem<UPCGSubsystem>()->Tick(1.0f / 60.0f);
		UPCGComponent* Component = FMapGeneratorTestAccess::PCG(Generator);
		if (Component->IsGenerating() && FPlatformTime::Seconds() - StartTime < 30.0)
		{
			return false;
		}
		Test->TestFalse(TEXT("PCG finishes generation"), Component->IsGenerating());
		if (Phase < 2)
		{
			Test->TestEqual(TEXT("80 cm contour samples four instances at 20 cm spacing without duplication"),
				MapGeneratorTests::CountInstances(Generator), 4);
		}
		if (Phase == 0)
		{
			++Phase;
			Generator->GenerateSplinePlacement();
			StartTime = FPlatformTime::Seconds();
			return false;
		}
		if (Phase == 1)
		{
			++Phase;
			Generator->ClearSplinePlacement();
			Test->TestEqual(TEXT("Cleanup removes generated mesh instances"), MapGeneratorTests::CountInstances(Generator), 0);
			FMapGeneratorTestAccess::ConfigureActorPlacement(Generator);
			Generator->GenerateSplinePlacement();
			StartTime = FPlatformTime::Seconds();
			return false;
		}
		TArray<AActor*> Actors;
		Generator->GetAttachedActors(Actors);
		Test->TestEqual(TEXT("Actor mode spawns four actors"), Actors.Num(), 4);
		Generator->ClearSplinePlacement();
		Actors.Reset();
		Generator->GetAttachedActors(Actors);
		Test->TestEqual(TEXT("Cleanup removes generated actors"), Actors.Num(), 0);
		MapGeneratorTests::DestroyWorld(World);
		return true;
	}
private:
	FAutomationTestBase* Test;
	UWorld* World;
	AMapGenerater* Generator;
	double StartTime;
	int32 Phase = 0;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMapGeneratorPCGTest,
	"Ter.MapImport.Generator.PCGDistancePlacement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMapGeneratorPCGTest::RunTest(const FString& Parameters)
{
	UWorld* World = MapGeneratorTests::CreateWorld();
	AMapGenerater* Generator = World->SpawnActor<AMapGenerater>();
	FMapGeneratorTestAccess::Configure(Generator);
	Generator->ProcessImage();
	FMapGeneratorTestAccess::ConfigurePlacement(Generator);
	Generator->GenerateSplinePlacement();
	if (!FMapGeneratorTestAccess::Graph(Generator))
	{
		AddError(TEXT("PCG placement graph was not constructed."));
		MapGeneratorTests::DestroyWorld(World);
		return false;
	}
	TestEqual(TEXT("Placement graph has four processing nodes"), FMapGeneratorTestAccess::Graph(Generator)->GetNodes().Num(), 4);
	ADD_LATENT_AUTOMATION_COMMAND(FMapGeneratorPlacementCommand(this, World, Generator));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMapGeneratorPersistenceTest,
	"Ter.MapImport.Generator.SaveAndReloadEditableMap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMapGeneratorPersistenceTest::RunTest(const FString& Parameters)
{
	MapGeneratorTests::FScopedTransactions Transactions;
	// This is a serialization test, not a content validation run. The temporary mount is removed below.
	const FScopedDisableValidateOnSave DisableValidateOnSave;
	const FString PackageTestName = TEXT("MapGenerator_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString TestDirectory = (FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir())
		/ TEXT("Automation/MapGeneratorPackages") / PackageTestName) + TEXT("/");
	IFileManager::Get().MakeDirectory(*TestDirectory, true);
	const FString MountPoint(TEXT("/MapGeneratorTests/"));
	FPackageName::RegisterMountPoint(MountPoint, TestDirectory);
	const FString PackageName = MountPoint + PackageTestName;
	UPackage* Package = CreatePackage(*PackageName);
	const UWorld::InitializationValues Values = UWorld::InitializationValues()
		.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, *PackageTestName, Package, true,
		ERHIFeatureLevel::Num, &Values);
	World->SetFlags(RF_Public | RF_Standalone);
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	AMapGenerater* Generator = World->SpawnActor<AMapGenerater>();
	FMapGeneratorTestAccess::Configure(Generator);
	Generator->ProcessImage();
	USplineComponent* Spline = FMapGeneratorTestAccess::Spline(Generator);
	const FVector EditedPoint = Spline->GetLocationAtSplinePoint(0, ESplineCoordinateSpace::Local) + FVector(3, 4, 0);
	Spline->SetLocationAtSplinePoint(0, EditedPoint, ESplineCoordinateSpace::Local);
	Generator->GenerateBuildings();
	const FString Filename = TestDirectory / (PackageTestName + TEXT(".umap"));
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bSaved = UPackage::SavePackage(Package, World, *Filename, SaveArgs);
	TestTrue(TEXT("Editable map package saves"), bSaved);
	UWorld* LoadedWorld = nullptr;
	if (bSaved)
	{
		// Keep the original objects alive, but free the package name so LoadPackage must read the file.
		Package->Rename(*(PackageName + TEXT("_Original")), nullptr, REN_DontCreateRedirectors | REN_NonTransactional);
		UPackage* LoadedPackage = LoadPackage(nullptr, *PackageName, LOAD_None);
		LoadedWorld = LoadedPackage ? UWorld::FindWorldInPackage(LoadedPackage) : nullptr;
		TestNotNull(TEXT("Map package reloads from disk"), LoadedWorld);
		AMapGenerater* LoadedGenerator = nullptr;
		if (LoadedWorld)
		{
			for (AActor* Actor : LoadedWorld->PersistentLevel->Actors)
			{
				if (AMapGenerater* Candidate = Cast<AMapGenerater>(Actor))
				{
					LoadedGenerator = Candidate;
					break;
				}
			}
		}
		TestNotNull(TEXT("Saved generator reloads"), LoadedGenerator);
		if (LoadedGenerator)
		{
			TestTrue(TEXT("Reloaded generator is a new object"), LoadedGenerator != Generator);
			TestEqual(TEXT("Processed geometry survives reload"), LoadedGenerator->GetProcessedResult().Polygons.Num(), 1);
			TestTrue(TEXT("Edited spline coordinates survive reload"), FMapGeneratorTestAccess::Spline(LoadedGenerator)
				->GetLocationAtSplinePoint(0, ESplineCoordinateSpace::Local).Equals(EditedPoint));
			TestEqual(TEXT("Generated building reference survives reload"), FMapGeneratorTestAccess::BuildingCount(LoadedGenerator), 1);
			TestTrue(TEXT("Loaded building owner points to loaded generator"),
				FMapGeneratorTestAccess::Building(LoadedGenerator)->GetOwner() == LoadedGenerator);
		}
	}
	if (LoadedWorld)
	{
		LoadedWorld->ClearFlags(RF_Standalone);
		LoadedWorld->DestroyWorld(false);
	}
	World->ClearFlags(RF_Standalone);
	MapGeneratorTests::DestroyWorld(World);
	FPackageName::UnRegisterMountPoint(MountPoint, TestDirectory);
	// Retain the temporary test package under Saved for inspection, never in project Content.
	return true;
}

class FMapSettlementCommand : public IAutomationLatentCommand
{
public:
	FMapSettlementCommand(FAutomationTestBase* InTest, UWorld* InWorld, AMapGenerater* InGenerator)
		: Test(InTest), World(InWorld), Generator(InGenerator), Started(FPlatformTime::Seconds()) {}
	virtual bool Update() override
	{
		World->GetSubsystem<UPCGSubsystem>()->Tick(1.f/60.f);
		if (FMapGeneratorTestAccess::SettlementPCG(Generator)->IsGenerating())
		{
			if (FPlatformTime::Seconds() - Started < 30.) { return false; }
			Test->AddError(TEXT("Settlement PCG generation timed out."));
			MapGeneratorTests::DestroyWorld(World);
			return true;
		}
		AActor* Target = FMapGeneratorTestAccess::Target(Generator);
		Test->TestNotNull(TEXT("PCG uses a runtime instance container"), Target);
		int32 Count = 0, Roads = 0;
		if (Target)
		{
			Test->TestFalse(TEXT("PCG instance owner is not editor-only"), Target->IsEditorOnly());
			TArray<UInstancedStaticMeshComponent*> Components;
			Target->GetComponents(Components);
			for (auto* Component : Components) { Count += Component->GetInstanceCount(); }
		}
		for (TActorIterator<AMapRoadSpline> It(World); It; ++It)
		{
			++Roads;
			Test->TestFalse(TEXT("Road actor is not editor-only"), It->IsEditorOnly());
			TArray<UInstancedStaticMeshComponent*> Segments;
			It->GetComponents(Segments);
			Test->TestTrue(TEXT("A centerline road produces instanced road tiles"), Segments.Num() > 0 && Segments[0]->GetInstanceCount() > 0);
		}
		Test->TestTrue(TEXT("Building and two details are instanced"), Count == 3);
		Test->TestEqual(TEXT("A solid road strip produces one PCG-managed spline actor"), Roads, 1);
		Test->TestEqual(TEXT("Tracked blockout buildings were replaced"), FMapGeneratorTestAccess::BuildingCount(Generator), 0);
		if (Phase++ == 0)
		{
			Generator->GenerateSettlementPCG();
			Started = FPlatformTime::Seconds();
			return false;
		}
		// Cleanup is ownership-scoped and must preserve unrelated actors in the same world.
		AMapRoadSpline* Unrelated = World->SpawnActor<AMapRoadSpline>();
		Generator->ClearSettlementPCG();
		Test->TestTrue(TEXT("Cleanup removes the previous runtime container"), !IsValid(Target));
		Roads = 0;
		for (TActorIterator<AMapRoadSpline> It(World); It; ++It) { ++Roads; }
		Test->TestEqual(TEXT("Cleanup removes generated roads and preserves the unrelated road"), Roads, 1);
		Test->TestTrue(TEXT("Unrelated road still exists"), IsValid(Unrelated));
		MapGeneratorTests::DestroyWorld(World);
		return true;
	}
private:
	FAutomationTestBase* Test;
	UWorld* World;
	AMapGenerater* Generator;
	double Started;
	int32 Phase = 0;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMapSettlementTest,
	"Ter.MapImport.Generator.SettlementPCGReplaceRegenerateAndCleanup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMapSettlementTest::RunTest(const FString& Parameters)
{
	UWorld* World = MapGeneratorTests::CreateWorld();
	AMapGenerater* Generator = World->SpawnActor<AMapGenerater>();
	FMapGeneratorTestAccess::Configure(Generator);
	FMapGeneratorTestAccess::ConfigureSettlement(Generator);
	Generator->ProcessImage();
	Generator->GenerateBuildings();
	Generator->GenerateSettlementPCG();
	ADD_LATENT_AUTOMATION_COMMAND(FMapSettlementCommand(this, World, Generator));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMapRoadDistanceTilesTest,
	"Ter.MapImport.Roads.DistanceTilesIgnoreControlPointDensity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMapRoadDistanceTilesTest::RunTest(const FString& Parameters)
{
	UWorld* World = MapGeneratorTests::CreateWorld();
	AMapRoadSpline* Sparse = World->SpawnActor<AMapRoadSpline>();
	AMapRoadSpline* Dense = World->SpawnActor<AMapRoadSpline>();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	Sparse->Configure({FVector::ZeroVector,FVector(10000,0,0)}, {400.f,400.f}, {Cube}, 1);
	TArray<FVector> Points;
	TArray<float> Widths;
	for (int32 I = 0; I <= 500; ++I) { Points.Add(FVector(I*20.,0,0)); Widths.Add(400.f); }
	Dense->Configure(Points, Widths, {Cube}, 1);
	auto Count = [](AMapRoadSpline* Road)
	{
		TArray<UInstancedStaticMeshComponent*> Groups;
		Road->GetComponents(Groups);
		int32 Result = 0;
		for (auto* Group : Groups) { Result += Group->GetInstanceCount(); }
		return Result;
	};
	TestEqual(TEXT("100 m of 4 m road creates 25 square tiles"), Count(Sparse), 25);
	TestEqual(TEXT("501 control points do not create 500 compressed tiles"), Count(Dense), Count(Sparse));
	Dense->RebuildRoad();
	TestEqual(TEXT("Editing and rebuilding a road does not duplicate its tiles"), Count(Dense), 25);
	MapGeneratorTests::DestroyWorld(World);
	return true;
}

#endif
