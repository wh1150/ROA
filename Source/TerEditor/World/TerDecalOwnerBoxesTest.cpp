// Copyright Epic Games, Inc. All Rights Reserved.
#if WITH_DEV_AUTOMATION_TESTS

#include "Map/TerDecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDecalOwnerBoxesTest, "Ter.Map.TerDecal.OnlyOwnerComponents",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDecalOwnerBoxesTest::RunTest(const FString& Parameters)
{
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/MapAssets/Decal/Graffiti/Materials/M_grafiti.M_grafiti"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("graffiti parent"), Material) || !TestNotNull(TEXT("cube"), Cube))
	{
		return false;
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	auto AddCube = [&](AActor* Actor, const TCHAR* Name, const FVector& Location)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Actor, Name);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetupAttachment(Actor->GetRootComponent());
		Mesh->SetRelativeLocation(Location);
		return Mesh;
	};

	// House: root, a cube under the decal (half size 50) and one far away. The decal is registered before the
	// meshes, as a Blueprint may do, so their transforms must be resolved without registration.
	AActor* House = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(House, TEXT("Root"));
	House->SetRootComponent(Root);
	Root->RegisterComponentWithWorld(World);
	UTerDecalComponent* Decal = NewObject<UTerDecalComponent>(House, TEXT("Decal"));
	Decal->SetupAttachment(Root);
	Decal->DecalSize = FVector(100.0);
	Decal->SetDecalMaterial(Material);
	UStaticMeshComponent* Near = AddCube(House, TEXT("Near"), FVector::ZeroVector);
	UStaticMeshComponent* Far = AddCube(House, TEXT("Far"), FVector(1000.0, 0.0, 0.0));
	Decal->RegisterComponentWithWorld(World);
	Near->RegisterComponentWithWorld(World);
	Far->RegisterComponentWithWorld(World);

	// Neighbour: a cube reaching into the decal box from +Y.
	AActor* Neighbour = World->SpawnActor<AActor>();
	USceneComponent* NeighbourRoot = NewObject<USceneComponent>(Neighbour, TEXT("Root"));
	Neighbour->SetRootComponent(NeighbourRoot);
	AddCube(Neighbour, TEXT("Wall"), FVector(0.0, 150.0, 0.0))->RegisterComponentWithWorld(World);
	NeighbourRoot->RegisterComponentWithWorld(World);

	const FVector OwnerPoint(0.0, 0.0, 50.0);     // top of the house cube
	const FVector NeighbourPoint(0.0, 110.0, 0.0); // inside the neighbour cube and the decal box, outside the house cube

	World->SendAllEndOfFrameUpdates();
	TestTrue(TEXT("filter is active by default"), Decal->IsOwnerFilterActive());
	TestEqual(TEXT("only the overlapping owner cube is used"), Decal->GetOwnerBoxes().Num(), 1);
	if (Decal->GetOwnerBoxes().Num() == 1)
	{
		TestTrue(TEXT("owner surface is inside"), Decal->GetOwnerBoxes()[0].Contains(OwnerPoint));
		TestFalse(TEXT("neighbour surface is outside"), Decal->GetOwnerBoxes()[0].Contains(NeighbourPoint));
	}

	// The instance carries the box as rows the material evaluates: |Row . (P, 1)| <= 1 inside.
	UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Decal->GetRenderMaterial());
	TestTrue(TEXT("filter builds an instance"), MID != nullptr);
	if (MID)
	{
		float Count = -1.0f;
		MID->GetScalarParameterValue(FHashedMaterialParameterInfo(UTerDecalComponent::OwnerBoxCountName), Count);
		TestEqual(TEXT("Owner Box Count"), Count, 1.0f);
		auto Inside = [MID](int32 Box, const FVector& Point)
		{
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				FLinearColor Row;
				MID->GetVectorParameterValue(FHashedMaterialParameterInfo(UTerDecalComponent::GetOwnerBoxParameterName(Box, Axis)), Row);
				if (FMath::Abs(Row.R * Point.X + Row.G * Point.Y + Row.B * Point.Z + Row.A) > 1.0f)
				{
					return false;
				}
			}
			return true;
		};
		TestTrue(TEXT("material keeps the owner surface"), Inside(0, OwnerPoint));
		TestFalse(TEXT("material drops the neighbour surface"), Inside(0, NeighbourPoint));
		TestFalse(TEXT("unused box keeps nothing"), Inside(1, OwnerPoint));
	}

	// Moving the house moves the boxes with it.
	House->SetActorLocation(FVector(0.0, 0.0, 500.0));
	World->SendAllEndOfFrameUpdates();
	TestTrue(TEXT("boxes follow the actor"), Decal->GetOwnerBoxes().Num() == 1 && Decal->GetOwnerBoxes()[0].Contains(OwnerPoint + FVector(0.0, 0.0, 500.0)));

	// Off: no filter, and with nothing else set the source material is drawn as is.
	Decal->SetOnlyOwnerComponents(false);
	World->SendAllEndOfFrameUpdates();
	TestFalse(TEXT("off disables the filter"), Decal->IsOwnerFilterActive());
	TestTrue(TEXT("off draws the source material"), Decal->GetRenderMaterial() == Material);

	// More owner meshes than boxes: they are merged, and every mesh stays covered.
	AActor* Planks = World->SpawnActor<AActor>();
	USceneComponent* PlankRoot = NewObject<USceneComponent>(Planks, TEXT("Root"));
	Planks->SetRootComponent(PlankRoot);
	PlankRoot->RegisterComponentWithWorld(World);
	UTerDecalComponent* PlankDecal = NewObject<UTerDecalComponent>(Planks, TEXT("PlankDecal"));
	PlankDecal->SetupAttachment(PlankRoot);
	PlankDecal->DecalSize = FVector(100.0);
	PlankDecal->SetDecalMaterial(Material);
	TArray<FVector> PlankCenters;
	for (int32 Index = 0; Index < 12; ++Index)
	{
		const FVector Center(0.0, -88.0 + Index * 16.0, 0.0);
		UStaticMeshComponent* Plank = AddCube(Planks, *FString::Printf(TEXT("Plank%d"), Index), Center);
		Plank->SetRelativeScale3D(FVector(0.1));
		Plank->RegisterComponentWithWorld(World);
		PlankCenters.Add(Center);
	}
	PlankDecal->RegisterComponentWithWorld(World);
	TestTrue(TEXT("merged down to the box budget"), PlankDecal->GetOwnerBoxes().Num() <= UTerDecalComponent::MaxOwnerBoxes);
	auto Covered = [PlankDecal](const FVector& Point)
	{
		return PlankDecal->GetOwnerBoxes().ContainsByPredicate([&Point](const FTerDecalOwnerBox& Box) { return Box.Contains(Point); });
	};
	for (const FVector& Center : PlankCenters)
	{
		TestTrue(FString::Printf(TEXT("plank at %s still covered"), *Center.ToString()), Covered(Center));
	}
	TestFalse(TEXT("space above the planks stays outside"), Covered(FVector(0.0, 0.0, 60.0)));

	// An owner without static meshes (a Decal Actor) is not filtered.
	AActor* DecalActor = World->SpawnActor<AActor>();
	UTerDecalComponent* Lone = NewObject<UTerDecalComponent>(DecalActor, TEXT("Lone"));
	DecalActor->SetRootComponent(Lone);
	Lone->SetDecalMaterial(Material);
	Lone->RegisterComponentWithWorld(World);
	TestFalse(TEXT("decal actor is not filtered"), Lone->IsOwnerFilterActive());
	TestTrue(TEXT("decal actor draws the source material"), Lone->GetRenderMaterial() == Material);
	return true;
}

#endif
