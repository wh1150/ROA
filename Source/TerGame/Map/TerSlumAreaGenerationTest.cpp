#if WITH_DEV_AUTOMATION_TESTS
#include "Components/SplineComponent.h"
#include "Engine/World.h"
#include "Map/PCGTerShantyClusters.h"
#include "Map/TerShantyAreaInfrastructure.h"
#include "Map/TerShantyHouse.h"
#include "Map/TerShantyLayout.h"
#include "Map/TerSplineActor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "PCGComponent.h"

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
	TArray<FString> Snapshot;
	for (int32 Run = 0; Run < 2; ++Run)
	{
		SpawnAreaInfrastructure(*Component, *Settings, Input, Layout, Classes);
		TArray<TObjectPtr<UPCGManagedResource>> Resources;
		Component->ForEachManagedResource([&](UPCGManagedResource *Resource) { Resources.Add(Resource); });
		int32 Houses = 0, Roads = 0, Poles = 0, Fences = 0;
		TArray<FString> Current;
		for (auto Resource : Resources)
		{
			if (auto *Actors = Cast<UPCGManagedActors>(Resource.Get()))
				for (const auto &Ref : Actors->GetMutableGeneratedActors())
					if (AActor *Actor = Ref.Get())
					{
						Houses += Actor->IsA<ATerShantyHouse>();
						Roads += Actor->IsA(Settings->AlleyRoadClass);
						Poles += Actor->IsA(Settings->PoleLineClass);
						Fences += Actor->IsA(Settings->FenceClass);
						Current.Add(Actor->GetClass()->GetPathName() + Actor->GetActorTransform().ToString());
					}
		}
		Current.Sort();
		TestEqual(TEXT("all house actors spawned"), Houses, Layout.Houses.Num());
		TestTrue(TEXT("road meshes spawned"), Roads > 0);
		TestTrue(TEXT("pole lines spawned"), Poles > 0);
		TestTrue(TEXT("fences spawned"), Fences > 0);
		AddInfo(FString::Printf(TEXT("Area run %d: houses=%d roads=%d poleLines=%d fences=%d"), Run, Houses, Roads,
		                        Poles, Fences));
		if (Run)
			TestTrue(TEXT("regeneration stable"), Snapshot == Current);
		Snapshot = MoveTemp(Current);
		Component->CleanupLocalImmediate(true);
		for (auto Resource : Resources)
			if (auto *Actors = Cast<UPCGManagedActors>(Resource.Get()))
				TestEqual(TEXT("generated actor ownership cleared"), Actors->GetMutableGeneratedActors().Num(), 0);
	}
	return true;
}
#endif
