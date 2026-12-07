// Copyright Epic Games, Inc. All Rights Reserved.
#if WITH_DEV_AUTOMATION_TESTS

#include "Map/TerCutoutCollision.h"
#include "Map/TerCutoutComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerCutoutCollisionTest, "Ter.Map.TerCutout.CutCollisionFollowsTheHole",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerCutoutCollisionTest::RunTest(const FString& Parameters)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("cube"), Cube))
	{
		return false;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	AActor* House = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(House, TEXT("Root"));
	House->SetRootComponent(Root);
	Root->RegisterComponentWithWorld(World);

	// A wall 100 thick along X, 300 x 300.
	UStaticMeshComponent* Wall = NewObject<UStaticMeshComponent>(House, TEXT("Wall"));
	Wall->SetStaticMesh(Cube);
	Wall->SetupAttachment(Root);
	Wall->SetRelativeScale3D(FVector(1.0, 3.0, 3.0));
	Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Wall->RegisterComponentWithWorld(World);

	// A box hole through the whole thickness, 80 x 80.
	UTerCutoutComponent* Cutout = NewObject<UTerCutoutComponent>(House, TEXT("Cutout"));
	Cutout->SetupAttachment(Root);
	Cutout->Shape = ETerCutoutShape::Box;
	Cutout->Extent = FVector(80.0, 40.0, 40.0);
	Cutout->HoleInset = 0.0f;
	Cutout->bCutCollision = true;
	Cutout->RegisterComponentWithWorld(World);

	auto FindProxy = [House, Wall]() -> UStaticMeshComponent*
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(House);
		for (UStaticMeshComponent* Mesh : Meshes)
		{
			if (Mesh->ComponentHasTag(TerCutoutCollision::ProxyTag) && Mesh->GetAttachParent() == Wall)
			{
				return Mesh;
			}
		}
		return nullptr;
	};
	auto Hits = [](UPrimitiveComponent* Component, double Y)
	{
		FHitResult Hit;
		const FCollisionQueryParams Params(NAME_None, true);
		return Component->LineTraceComponent(Hit, FVector(-200.0, Y, 0.0), FVector(200.0, Y, 0.0), Params);
	};

	Cutout->ApplyCutout();
	UStaticMeshComponent* Proxy = FindProxy();
	if (!TestNotNull(TEXT("cut wall has a collision proxy"), Proxy))
	{
		return false;
	}
	TestEqual(TEXT("cut wall's own collision is off"), Wall->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	TestEqual(TEXT("proxy takes the wall's collision"), Proxy->GetCollisionEnabled(), ECollisionEnabled::QueryAndPhysics);
	TestFalse(TEXT("proxy is not drawn"), Proxy->IsVisible());
	TestFalse(TEXT("trace through the hole passes"), Hits(Proxy, 0.0));
	TestTrue(TEXT("trace beside the hole hits"), Hits(Proxy, 100.0));

	// Applying again with nothing changed keeps the same proxy and mesh.
	UStaticMesh* FirstMesh = Proxy->GetStaticMesh();
	Cutout->ApplyCutout();
	TestEqual(TEXT("re-apply keeps the proxy"), FindProxy(), Proxy);
	TestTrue(TEXT("re-apply keeps the collision mesh"), Proxy->GetStaticMesh() == FirstMesh);

	// Turning the option off gives the wall its collision back while the visual cut stays.
	Cutout->bCutCollision = false;
	Cutout->ApplyCutout();
	TestNull(TEXT("option off removes the proxy"), FindProxy());
	TestEqual(TEXT("option off restores the wall's collision"), Wall->GetCollisionEnabled(), ECollisionEnabled::QueryAndPhysics);

	Cutout->bCutCollision = true;
	Cutout->ApplyCutout();
	TestNotNull(TEXT("option on again recreates the proxy"), FindProxy());
	Cutout->ClearCutout();
	TestNull(TEXT("release removes the proxy"), FindProxy());
	TestEqual(TEXT("release restores the wall's collision"), Wall->GetCollisionEnabled(), ECollisionEnabled::QueryAndPhysics);
	TestTrue(TEXT("restored wall blocks the old hole"), Hits(Wall, 0.0));

	// A cube turned 45 degrees: a small cutter in the corner of its world box overlaps the box but misses the cube.
	UStaticMeshComponent* Turned = NewObject<UStaticMeshComponent>(House, TEXT("Turned"));
	Turned->SetStaticMesh(Cube);
	Turned->SetupAttachment(Root);
	Turned->SetRelativeLocationAndRotation(FVector(0.0, 300.0, 0.0), FRotator(0.0, 45.0, 0.0));
	Turned->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Turned->RegisterComponentWithWorld(World);
	UTerCutoutComponent* Corner = NewObject<UTerCutoutComponent>(House, TEXT("Corner"));
	Corner->SetupAttachment(Root);
	Corner->Shape = ETerCutoutShape::Box;
	Corner->Extent = FVector(8.0);
	Corner->HoleInset = 0.0f;
	Corner->bCutCollision = true;
	Corner->SetRelativeLocation(FVector(60.0, 360.0, 0.0));
	Corner->RegisterComponentWithWorld(World);
	Corner->ApplyCutout();
	auto HasProxy = [House, Turned]()
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(House);
		return Meshes.ContainsByPredicate([Turned](const UStaticMeshComponent* Mesh)
		{
			return Mesh->ComponentHasTag(TerCutoutCollision::ProxyTag) && Mesh->GetAttachParent() == Turned;
		});
	};
	TestFalse(TEXT("a mesh the cutter misses gets no proxy"), HasProxy());
	TestEqual(TEXT("a mesh the cutter misses keeps its collision"), Turned->GetCollisionEnabled(), ECollisionEnabled::QueryAndPhysics);
	TestTrue(TEXT("a missed mesh is recorded, so the cut is not run again"), TerCutoutCollision::IsUpToDate(Turned));
	Corner->ClearCutout();
	TestTrue(TEXT("release clears the missed record"), TerCutoutCollision::IsUpToDate(Turned));
	return true;
}

#endif
