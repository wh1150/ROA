// Copyright Epic Games, Inc. All Rights Reserved.
#if WITH_DEV_AUTOMATION_TESTS

#include "Map/TerCutoutComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerCutoutDistanceFieldTest, "Ter.Map.TerCutout.CutMeshesLeaveDistanceFieldLighting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerCutoutDistanceFieldTest::RunTest(const FString& Parameters)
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
	auto AddCube = [&](const TCHAR* Name, const FVector& Location)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(House, Name);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetupAttachment(Root);
		Mesh->SetRelativeLocation(Location);
		Mesh->RegisterComponentWithWorld(World);
		return Mesh;
	};
	UStaticMeshComponent* Wall = AddCube(TEXT("Wall"), FVector::ZeroVector);
	// A mesh the user already took out of distance field lighting must stay out after the cutout leaves.
	UStaticMeshComponent* UserOff = AddCube(TEXT("UserOff"), FVector(0.0, 60.0, 0.0));
	UserOff->SetAffectDistanceFieldLighting(false);

	UTerCutoutComponent* Cutout = NewObject<UTerCutoutComponent>(House, TEXT("Cutout"));
	Cutout->SetupAttachment(Root);
	Cutout->Shape = ETerCutoutShape::Box;
	Cutout->Extent = FVector(40.0);
	Cutout->SetRelativeLocation(FVector(0.0, 30.0, 0.0));
	Cutout->RegisterComponentWithWorld(World);

	Cutout->ApplyCutout();
	TestFalse(TEXT("cut mesh leaves distance field lighting"), Wall->bAffectDistanceFieldLighting != 0);
	TestFalse(TEXT("user's off mesh stays off"), UserOff->bAffectDistanceFieldLighting != 0);

	TInlineComponentArray<UStaticMeshComponent*> Meshes(House);
	for (const UStaticMeshComponent* Mesh : Meshes)
	{
		if (Mesh->ComponentHasTag(TEXT("TerCutoutCap")))
		{
			TestFalse(TEXT("fill mesh has no distance field lighting"), Mesh->bAffectDistanceFieldLighting != 0);
		}
	}

	Cutout->ClearCutout();
	TestTrue(TEXT("released mesh is back in distance field lighting"), Wall->bAffectDistanceFieldLighting != 0);
	TestFalse(TEXT("user's off mesh is not turned on by the release"), UserOff->bAffectDistanceFieldLighting != 0);
	return true;
}

#endif
