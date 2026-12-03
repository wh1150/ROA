#if WITH_DEV_AUTOMATION_TESTS
#include "Components/SplineComponent.h"
#include "Data/PCGSplineData.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Map/PCGTerShantyClusters.h"
#include "Map/PCGTerSlumCorridor.h"
#include "Map/TerShantyAreaInfrastructure.h"
#include "Map/TerShantyHouse.h"
#include "Map/TerShantyLayout.h"
#include "Map/TerSplineActor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "PCGComponent.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGManagedResource.h"
#include "PCGPin.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSlumAreaGenerationTest, "Ter.Map.SlumArea.GenerationAndCleanup",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSlumAreaGenerationTest::RunTest(const FString &)
{
	using namespace TerShanty;
	FLayoutInput Input;
	Input.Zones.Add({{{0, 0}, {18000, 0}, {18000, 18000}, {0, 18000}}});
	Input.Roads.Add({{{0, 0}, {18000, 0}}, 450});
	Input.GroundZ = [](double, double) -> TOptional<double> { return 0.; };
	TArray<UClass *> Classes;
	for (int32 I = 1; I <= 31; ++I)
	{
		UClass *Class = LoadClass<ATerShantyHouse>(
		    nullptr,
		    *FString::Printf(TEXT("/Game/Ter/Map/M1_OldCity/Shanty/Houses/BP_Slum_House_%02d.BP_Slum_House_%02d_C"), I, I));
		if (!TestNotNull(TEXT("house class"), Class))
			return false;
		FBox Bounds;
		FVector2D Front;
		FVector Door, Wire;
		if (!ATerShantyHouse::GetBlueprintLayout(Class, Bounds, Front, Door, Wire))
			continue;
		FHouseTypeInfo Type;
		Type.Index = Classes.Num();
		Type.Footprint = FBox2D(FVector2D(Bounds.Min), FVector2D(Bounds.Max));
		Type.Front = Front;
		Type.Door = Door;
		Type.DropWire = Wire;
		Classes.Add(Class);
		Input.HouseTypes.Add(Type);
	}
	FLayoutParams Params;
	Params.bGenerateAreaInfrastructure = true;
    Params.bPlaceHouses = true;
	const auto Layout = BuildLayout(Input, Params, false);
	const auto Repeat = BuildLayout(Input, Params, false);
	TestTrue(TEXT("houses generated"), !Layout.Houses.IsEmpty());
	TestTrue(TEXT("continuous alley paths generated"), !Layout.AlleyPaths.IsEmpty());
	TestEqual(TEXT("seeded house count"), Layout.Houses.Num(), Repeat.Houses.Num());
	TestEqual(TEXT("seeded path count"), Layout.AlleyPaths.Num(), Repeat.AlleyPaths.Num());
	for (int32 I = 0; I < Layout.Houses.Num(); ++I)
		TestTrue(TEXT("seeded placements"), Layout.Houses[I].Location.Equals(Repeat.Houses[I].Location) &&
		                                        Layout.Houses[I].TypeIndex == Repeat.Houses[I].TypeIndex);
	UWorld *World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	AActor *Owner = World->SpawnActor<AActor>();
	auto *Component = NewObject<UPCGComponent>(Owner);
	Component->RegisterComponentWithWorld(World);
	auto *Settings = NewObject<UPCGTerShantyClustersSettings>();
	Settings->bGenerateAreaInfrastructure = true;
	Settings->AlleyRoadClass =
	    LoadClass<ATerSplineActor>(nullptr, TEXT("/Game/Ter/Map/Spline/BP_Road_Shanty.BP_Road_Shanty_C"));
	Settings->PoleLineClass =
	    LoadClass<ATerSplineActor>(nullptr, TEXT("/Game/Ter/Map/Spline/BP_PowerLine_Random.BP_PowerLine_Random_C"));
	Settings->FenceClass = LoadClass<AActor>(nullptr, TEXT("/Game/Ter/Map/M1_OldCity/Shanty/BP_Fence.BP_Fence_C"));
	if (!Settings->AlleyRoadClass || !Settings->PoleLineClass || !Settings->FenceClass)
		return false;
	auto CountManagedActors = [](const UPCGComponent *PCG)
	{
		int32 Count = 0;
		PCG->ForEachConstManagedResource([&](const UPCGManagedResource *Resource)
		{
			if (Resource && Resource->IsA<UPCGManagedActors>())
				++Count;
		});
		return Count;
	};
	auto GatherGenerated = [&](TSet<AActor *> *Known, TArray<AActor *> &OutSpawned, int32 &OutHouses, int32 &OutRoads,
	                           int32 &OutPoles, int32 &OutFences)
	{
		OutSpawned.Reset();
		OutHouses = OutRoads = OutPoles = OutFences = 0;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor *Actor = *It;
			if (!IsValid(Actor) || (Known && Known->Contains(Actor)))
				continue;
			OutSpawned.Add(Actor);
			OutHouses += Actor->IsA<ATerShantyHouse>();
			OutRoads += Actor->IsA(Settings->AlleyRoadClass);
			OutPoles += Actor->IsA(Settings->PoleLineClass);
			OutFences += Actor->IsA(Settings->FenceClass);
		}
	};
	TSet<AActor *> InitialActors;
	for (TActorIterator<AActor> It(World); It; ++It)
		InitialActors.Add(*It);
	TArray<FString> Snapshot;
	for (int32 Run = 0; Run < 2; ++Run)
	{
		SpawnAreaInfrastructure(*Component, *Settings, Input, Layout, Classes);
		TestEqual(TEXT("area component holds zero UPCGManagedActors"), CountManagedActors(Component), 0);
		TArray<AActor *> Spawned;
		int32 Houses = 0, Roads = 0, Poles = 0, Fences = 0;
		GatherGenerated(&InitialActors, Spawned, Houses, Roads, Poles, Fences);
		TArray<FString> Current;
		for (AActor *Actor : Spawned)
			Current.Add(Actor->GetClass()->GetPathName() + Actor->GetActorTransform().ToString());
		Current.Sort();
		TestEqual(TEXT("all house actors spawned"), Houses, Layout.Houses.Num());
		TestTrue(TEXT("road meshes spawned"), Roads > 0);
		TestTrue(TEXT("pole lines spawned"), Poles > 0);
		TestEqual(TEXT("no fences spawned by area PCG"), Fences, 0);
		AddInfo(FString::Printf(TEXT("Area run %d: houses=%d roads=%d poleLines=%d fences=%d"), Run, Houses, Roads,
		                        Poles, Fences));
		if (Run)
			TestTrue(TEXT("regeneration stable"), Snapshot == Current);
		Snapshot = MoveTemp(Current);
		Component->CleanupLocalImmediate(true);
		int32 PostHouses = 0, PostRoads = 0, PostPoles = 0, PostFences = 0;
		TArray<AActor *> PostCleanup;
		GatherGenerated(&InitialActors, PostCleanup, PostHouses, PostRoads, PostPoles, PostFences);
		TestEqual(TEXT("houses survive PCG cleanup"), PostHouses, Houses);
		TestEqual(TEXT("roads survive PCG cleanup"), PostRoads, Roads);
		TestEqual(TEXT("pole lines survive PCG cleanup"), PostPoles, Poles);
		for (AActor *Actor : PostCleanup)
			World->DestroyActor(Actor);
	}
	{
		AActor *CorridorOwner = World->SpawnActor<AActor>();
		InitialActors.Add(CorridorOwner);
		UPCGComponent *CorridorComp = NewObject<UPCGComponent>(CorridorOwner);
		CorridorComp->RegisterComponentWithWorld(World);
		UPCGSplineData *Spline = NewObject<UPCGSplineData>();
		const TArray<FSplinePoint> Points{
			FSplinePoint(0, FVector(0, 0, 0), ESplinePointType::Linear),
			FSplinePoint(1, FVector(15000, 0, 0), ESplinePointType::Linear),
		};
		Spline->Initialize(Points, false, FTransform::Identity);
		auto *CorridorSettings = NewObject<UPCGTerSlumCorridorSettings>();
		CorridorSettings->HouseClasses = {Classes[0]};
		CorridorSettings->bProjectToLandscape = false;
		CorridorSettings->bApplyRoadGround = false;
		FPCGDataCollection CorridorInput;
		CorridorInput.TaggedData.AddDefaulted_GetRef().Data = Spline;
		CorridorInput.TaggedData.Last().Pin = PCGPinConstants::DefaultInputLabel;
		CorridorInput.TaggedData.AddDefaulted_GetRef().Data = CorridorSettings;
		CorridorInput.TaggedData.Last().Pin = TEXT("Settings");
		const FPCGElementPtr Element = CorridorSettings->GetElement();
		TUniquePtr<FPCGContext> Context(Element->Initialize(FPCGInitializeElementParams(&CorridorInput, CorridorComp, nullptr)));
		Context->InitializeSettings();
		Context->AsyncState.NumAvailableTasks = 1;
		Context->AsyncState.bIsRunningOnMainThread = true;
		Context->AsyncState.EndTime = TNumericLimits<double>::Max();
		bool Done = false;
		for (int32 Step = 0; Step < 64 && !Done; ++Step)
			Done = Element->Execute(Context.Get());
		TestTrue(TEXT("corridor element completed"), Done);
		TestEqual(TEXT("corridor component holds zero UPCGManagedActors"), CountManagedActors(CorridorComp), 0);
		TArray<AActor *> CorridorSpawned;
		int32 CorridorHouses = 0, CorridorRoads = 0, CorridorPoles = 0, CorridorFences = 0;
		GatherGenerated(&InitialActors, CorridorSpawned, CorridorHouses, CorridorRoads, CorridorPoles, CorridorFences);
		TestTrue(TEXT("corridor spawned at least one house"), CorridorHouses > 0);
		TestEqual(TEXT("corridor spawned zero fences"), CorridorFences, 0);
		CorridorComp->CleanupLocalImmediate(true);
		int32 PostHouses = 0, PostRoads = 0, PostPoles = 0, PostFences = 0;
		TArray<AActor *> PostCleanup;
		GatherGenerated(&InitialActors, PostCleanup, PostHouses, PostRoads, PostPoles, PostFences);
		TestEqual(TEXT("corridor houses survive PCG cleanup"), PostHouses, CorridorHouses);
	}
	return true;
}
#endif
