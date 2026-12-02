// Copyright Epic Games, Inc. All Rights Reserved.

#include "Rendering/TerCustomStencil.h"
#include "Rendering/TerMeshBlendColoring.h"
#include "../../Rendering/TerMeshBlendEditorSubsystem.h"
#include "Rendering/TerMeshBlendTypes.h"
#include "Rendering/TerMeshBlendVolume.h"
#include "Rendering/TerMeshBlendWorldSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace TerMeshBlendTestPrivate
{
	static AStaticMeshActor* SpawnCubeActor(
		UWorld* World,
		UStaticMesh* CubeMesh,
		const FVector& Location,
		const FVector& Scale = FVector::OneVector)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Location, FRotator::ZeroRotator, Params);
		if (Actor && Actor->GetStaticMeshComponent())
		{
			Actor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			Actor->GetStaticMeshComponent()->SetStaticMesh(CubeMesh);
			Actor->SetActorScale3D(Scale);
			Actor->GetStaticMeshComponent()->UpdateBounds();
		}
		return Actor;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerMeshBlendGraphColoringTest,
	"Ter.Rendering.MeshBlend.GraphColoring",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMeshBlendGraphColoringTest::RunTest(const FString& Parameters)
{
	// 1. 3x3x2 adjacent grid with a fixed Landscape node (ID 1) at the bottom.
	TArray<FTerMeshBlendColoringNode> Nodes;
	FTerMeshBlendColoringNode& LandscapeNode = Nodes.AddDefaulted_GetRef();
	LandscapeNode.WorldBounds = FBox(FVector(-500, -500, -50), FVector(500, 500, 0));
	LandscapeNode.PaddingCm = 10.0f;
	LandscapeNode.bIsFixed = true;
	LandscapeNode.FixedColor = TerCustomStencil::LandscapeBlendId;

	for (int32 Z = 0; Z < 2; ++Z)
	{
		for (int32 Y = 0; Y < 3; ++Y)
		{
			for (int32 X = 0; X < 3; ++X)
			{
				FTerMeshBlendColoringNode& Node = Nodes.AddDefaulted_GetRef();
				const FVector Min(X * 100.0, Y * 100.0, Z * 100.0);
				Node.WorldBounds = FBox(Min, Min + FVector(100.0));
				Node.PaddingCm = 10.0f;
			}
		}
	}

	const FTerMeshBlendColoringResult GridResult = TerMeshBlend::AssignMeshBlendIds(
		Nodes,
		TerCustomStencil::MeshBlendFirstObjectId,
		TerCustomStencil::MeshBlendIdMax);

	TestEqual(TEXT("3x3x2 grid assigns all nodes"), GridResult.AssignedColors.Num(), Nodes.Num());
	TestEqual(TEXT("3x3x2 grid has zero conflicts"), GridResult.ConflictCount, 0);
	TestEqual(TEXT("Landscape keeps fixed ID 1"), GridResult.AssignedColors[0], TerCustomStencil::LandscapeBlendId);

	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		const FBox BoxA = Nodes[i].WorldBounds.ExpandBy(Nodes[i].PaddingCm);
		if (i > 0)
		{
			TestTrue(TEXT("Object ID avoids reserved Landscape ID 1"),
				GridResult.AssignedColors[i] >= TerCustomStencil::MeshBlendFirstObjectId
				&& GridResult.AssignedColors[i] <= TerCustomStencil::MeshBlendIdMax);
		}
		for (int32 j = i + 1; j < Nodes.Num(); ++j)
		{
			const FBox BoxB = Nodes[j].WorldBounds.ExpandBy(Nodes[j].PaddingCm);
			if (BoxA.Intersect(BoxB))
			{
				TestNotEqual(TEXT("Adjacent boxes receive distinct IDs"),
					GridResult.AssignedColors[i], GridResult.AssignedColors[j]);
			}
		}
	}

	// 2. Complete K_32 graph over 30 object colors [2..31] forces safe minimum-conflict fallback.
	TArray<FTerMeshBlendColoringNode> CliqueNodes;
	for (int32 i = 0; i < 32; ++i)
	{
		FTerMeshBlendColoringNode& Node = CliqueNodes.AddDefaulted_GetRef();
		Node.WorldBounds = FBox(FVector(0, 0, 0), FVector(100, 100, 100));
		Node.PaddingCm = 10.0f;
	}
	const FTerMeshBlendColoringResult CliqueResult = TerMeshBlend::AssignMeshBlendIds(
		CliqueNodes,
		TerCustomStencil::MeshBlendFirstObjectId,
		TerCustomStencil::MeshBlendIdMax);
	TestTrue(TEXT("Saturated K_32 reports conflicts cleanly"), CliqueResult.ConflictCount > 0);
	for (int32 Color : CliqueResult.AssignedColors)
	{
		TestTrue(TEXT("Fallback color stays within valid object range"),
			Color >= TerCustomStencil::MeshBlendFirstObjectId && Color <= TerCustomStencil::MeshBlendIdMax);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerMeshBlendISMBucketsTest,
	"Ter.Rendering.MeshBlend.ISMBuckets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMeshBlendISMBucketsTest::RunTest(const FString& Parameters)
{
	// 3x3 touching 100x100x100 wall panels along X/Z.
	const FBox LocalBounds(FVector(-50.0, -5.0, -50.0), FVector(50.0, 5.0, 50.0));
	TArray<FTransform> Transforms;
	for (int32 Z = 0; Z < 3; ++Z)
	{
		for (int32 X = 0; X < 3; ++X)
		{
			Transforms.Emplace(FVector(X * 100.0, 0.0, Z * 100.0));
		}
	}

	const float Padding = 10.0f;
	const TArray<TArray<FTransform>> Buckets = TerMeshBlend::SplitTransformsIntoBlendBuckets(
		LocalBounds, Transforms, Padding);

	TestTrue(TEXT("3x3 grid splits into <= 4 buckets"), Buckets.Num() >= 2 && Buckets.Num() <= 4);

	int32 TotalInstances = 0;
	for (const TArray<FTransform>& Bucket : Buckets)
	{
		TotalInstances += Bucket.Num();
		for (int32 a = 0; a < Bucket.Num(); ++a)
		{
			const FBox BoxA = LocalBounds.TransformBy(Bucket[a]).ExpandBy(Padding);
			for (int32 b = a + 1; b < Bucket.Num(); ++b)
			{
				const FBox BoxB = LocalBounds.TransformBy(Bucket[b]).ExpandBy(Padding);
				TestFalse(TEXT("No two adjacent instances share the same ISM bucket"), BoxA.Intersect(BoxB));
			}
		}
	}
	TestEqual(TEXT("All 9 instances preserved across buckets"), TotalInstances, 9);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerMeshBlendVolumeBakeAndClearTest,
	"Ter.Rendering.MeshBlend.VolumeBakeAndClear",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMeshBlendVolumeBakeAndClearTest::RunTest(const FString& Parameters)
{
	UTerMeshBlendEditorSubsystem* Subsystem = GEditor
		? GEditor->GetEditorSubsystem<UTerMeshBlendEditorSubsystem>()
		: nullptr;
	if (!TestNotNull(TEXT("TerMeshBlendEditorSubsystem available"), Subsystem))
	{
		return false;
	}

	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("Engine Cube mesh loaded"), CubeMesh))
	{
		return false;
	}

	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (!TestNotNull(TEXT("Temporary preview world created"), TestWorld))
	{
		return false;
	}

	FActorSpawnParameters VolParams;
	VolParams.ObjectFlags |= RF_Transient;
	ATerMeshBlendVolume* Volume = TestWorld->SpawnActor<ATerMeshBlendVolume>(FVector::ZeroVector, FRotator::ZeroRotator, VolParams);
	Volume->BoundsBox->SetBoxExtent(FVector(500.0, 500.0, 500.0), false);
	Volume->DefaultBlendSize = ETerMeshBlendSize::Medium;
	Volume->AdjacencyPaddingCm = 20.0f;

	// Two touching cubes inside volume: one tagged Small, one using volume default (Medium).
	AStaticMeshActor* InsideA = TerMeshBlendTestPrivate::SpawnCubeActor(TestWorld, CubeMesh, FVector(0.0, 0.0, 0.0));
	InsideA->Tags.Add(TerMeshBlend::TagSmall);
	AStaticMeshActor* InsideB = TerMeshBlendTestPrivate::SpawnCubeActor(TestWorld, CubeMesh, FVector(95.0, 0.0, 0.0));
	// Third cube inside volume tagged Large, touching B.
	AStaticMeshActor* InsideC = TerMeshBlendTestPrivate::SpawnCubeActor(TestWorld, CubeMesh, FVector(190.0, 0.0, 0.0));
	InsideC->Tags.Add(TerMeshBlend::TagLarge);

	// Excluded actor inside volume.
	AStaticMeshActor* ExcludedActor = TerMeshBlendTestPrivate::SpawnCubeActor(TestWorld, CubeMesh, FVector(0.0, 150.0, 0.0));
	ExcludedActor->Tags.Add(TerMeshBlend::TagExclude);

	// Reserved stencil (246) actor inside volume must stay untouched.
	AStaticMeshActor* ReservedActor = TerMeshBlendTestPrivate::SpawnCubeActor(TestWorld, CubeMesh, FVector(0.0, -150.0, 0.0));
	ReservedActor->GetStaticMeshComponent()->SetRenderCustomDepth(true);
	ReservedActor->GetStaticMeshComponent()->SetCustomDepthStencilValue(TerCustomStencil::CinematicMask);

	// Outside actor must stay untouched.
	AStaticMeshActor* OutsideActor = TerMeshBlendTestPrivate::SpawnCubeActor(TestWorld, CubeMesh, FVector(2000.0, 0.0, 0.0));

	const FTerMeshBlendBakeReport Report = Subsystem->BakeVolume(Volume);
	TestEqual(TEXT("Baked 1 volume"), Report.VolumeCount, 1);
	TestEqual(TEXT("Assigned 3 inside meshes"), Report.AssignedComponents, 3);
	TestEqual(TEXT("Skipped excluded and reserved components"), Report.SkippedComponents, 2);
	TestEqual(TEXT("Zero coloring conflicts"), Report.ConflictCount, 0);

	const int32 StencilA = InsideA->GetStaticMeshComponent()->CustomDepthStencilValue;
	const int32 StencilB = InsideB->GetStaticMeshComponent()->CustomDepthStencilValue;
	const int32 StencilC = InsideC->GetStaticMeshComponent()->CustomDepthStencilValue;

	TestTrue(TEXT("InsideA enabled CustomDepth"), InsideA->GetStaticMeshComponent()->bRenderCustomDepth != 0);
	TestTrue(TEXT("InsideB enabled CustomDepth"), InsideB->GetStaticMeshComponent()->bRenderCustomDepth != 0);
	TestTrue(TEXT("InsideC enabled CustomDepth"), InsideC->GetStaticMeshComponent()->bRenderCustomDepth != 0);

	TestEqual(TEXT("InsideA encoded Small size"), TerCustomStencil::DecodeMeshBlendSize(StencilA), static_cast<int32>(ETerMeshBlendSize::Small));
	TestEqual(TEXT("InsideB encoded Medium size"), TerCustomStencil::DecodeMeshBlendSize(StencilB), static_cast<int32>(ETerMeshBlendSize::Medium));
	TestEqual(TEXT("InsideC encoded Large size"), TerCustomStencil::DecodeMeshBlendSize(StencilC), static_cast<int32>(ETerMeshBlendSize::Large));

	TestNotEqual(TEXT("Touching A and B got distinct IDs"),
		TerCustomStencil::DecodeMeshBlendId(StencilA), TerCustomStencil::DecodeMeshBlendId(StencilB));
	TestNotEqual(TEXT("Touching B and C got distinct IDs"),
		TerCustomStencil::DecodeMeshBlendId(StencilB), TerCustomStencil::DecodeMeshBlendId(StencilC));

	TestFalse(TEXT("Excluded actor has no CustomDepth"), ExcludedActor->GetStaticMeshComponent()->bRenderCustomDepth != 0);
	TestEqual(TEXT("Reserved actor kept CinematicMask 246"),
		ReservedActor->GetStaticMeshComponent()->CustomDepthStencilValue, TerCustomStencil::CinematicMask);
	TestFalse(TEXT("Outside actor has no CustomDepth"), OutsideActor->GetStaticMeshComponent()->bRenderCustomDepth != 0);

	// ClearVolume clears only the 3 MeshBlend actors and preserves ReservedActor.
	const int32 Cleared = Subsystem->ClearVolume(Volume);
	TestEqual(TEXT("ClearVolume cleared 3 MeshBlend components"), Cleared, 3);
	TestFalse(TEXT("InsideA CustomDepth cleared"), InsideA->GetStaticMeshComponent()->bRenderCustomDepth != 0);
	TestEqual(TEXT("InsideA Stencil cleared to 0"), InsideA->GetStaticMeshComponent()->CustomDepthStencilValue, 0);
	TestTrue(TEXT("Reserved actor still keeps CustomDepth"), ReservedActor->GetStaticMeshComponent()->bRenderCustomDepth != 0);
	TestEqual(TEXT("Reserved actor still keeps 246"),
		ReservedActor->GetStaticMeshComponent()->CustomDepthStencilValue, TerCustomStencil::CinematicMask);

	TestWorld->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerMeshBlendWorldSubsystemVolumesTest,
	"Ter.Rendering.MeshBlend.WorldSubsystemVolumes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerMeshBlendWorldSubsystemVolumesTest::RunTest(const FString& Parameters)
{
	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (!TestNotNull(TEXT("Temporary preview world created"), TestWorld))
	{
		return false;
	}

	UTerMeshBlendWorldSubsystem* WorldSub = TestWorld->GetSubsystem<UTerMeshBlendWorldSubsystem>();
	if (!TestNotNull(TEXT("WorldSubsystem created for EditorPreview world"), WorldSub))
	{
		TestWorld->DestroyWorld(false);
		return false;
	}

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;

	ATerMeshBlendVolume* LowPriority = TestWorld->SpawnActor<ATerMeshBlendVolume>(FVector(100, 0, 0), FRotator::ZeroRotator, Params);
	LowPriority->Priority = 1;
	LowPriority->FadeDistance = 50.0f;

	ATerMeshBlendVolume* HighPriority = TestWorld->SpawnActor<ATerMeshBlendVolume>(FVector(500, 200, 0), FRotator::ZeroRotator, Params);
	HighPriority->Priority = 10;
	HighPriority->FadeDistance = 120.0f;

	ATerMeshBlendVolume* DisabledVol = TestWorld->SpawnActor<ATerMeshBlendVolume>(FVector(0, 0, 0), FRotator::ZeroRotator, Params);
	DisabledVol->bEnabled = false;
	DisabledVol->Priority = 100;

	const TArray<ATerMeshBlendVolume*> Active = WorldSub->GetActiveVolumes();
	TestEqual(TEXT("Only enabled volumes returned"), Active.Num(), 2);
	if (Active.Num() == 2)
	{
		TestEqual(TEXT("Higher priority volume sorted first"), Active[0], HighPriority);
		TestEqual(TEXT("Lower priority volume sorted second"), Active[1], LowPriority);
	}

	const TArray<FTerMeshBlendVolumeSnapshot> Snapshots = WorldSub->GatherActiveVolumeSnapshots();
	TestEqual(TEXT("Snapshots count matches enabled volumes"), Snapshots.Num(), 2);
	if (Snapshots.Num() == 2)
	{
		const FVector3f LocalCenter = Snapshots[0].WorldToLocal.TransformPosition(FVector3f(500, 200, 0));
		TestTrue(TEXT("Snapshot WorldToLocal maps volume center to zero"), LocalCenter.IsNearlyZero(0.01f));
		TestEqual(TEXT("Snapshot FadeDistance preserved"), Snapshots[0].FadeDistance, 120.0f);
	}

	HighPriority->Destroy();
	TestEqual(TEXT("Destroyed volume unregistered from subsystem"), WorldSub->GetActiveVolumes().Num(), 1);

	TestWorld->DestroyWorld(false);
	return true;
}

#endif
