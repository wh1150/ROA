// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "MapImport/TerBlueprintLevelPasteTool.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerBlueprintLevelPasteToolTest, "Ter.MapImport.BlueprintLevelPaste.T3DParse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerBlueprintLevelPasteToolTest::RunTest(const FString& Parameters)
{
	const FString SampleT3D = TEXT(
		"Begin Map\n"
		"   Begin Level\n"
		"      Begin Actor Class=/Script/Engine.StaticMeshActor Name=SM_Window_212 Archetype=/Script/Engine.StaticMeshActor'/Script/Engine.Default__StaticMeshActor'\n"
		"         Begin Object Class=/Script/Engine.StaticMeshComponent Name=\"StaticMeshComponent0\"\n"
		"         End Object\n"
		"         Begin Object Name=\"StaticMeshComponent0\"\n"
		"            StaticMesh=\"/Script/Engine.StaticMesh'/Game/FutureSlums/Meshes/SM_Wall_Basic_01.SM_Wall_Basic_01'\"\n"
		"            OverrideMaterials(0)=\"/Script/Engine.MaterialInstanceConstant'/Game/FutureSlums/Materials/MI_Wall_01.MI_Wall_01'\"\n"
		"            OverrideMaterials(1)=None\n"
		"            RelativeLocation=(X=-30581.000000,Y=-3598.000000,Z=404.000000)\n"
		"            RelativeRotation=(Pitch=0.000000,Yaw=90.000000,Roll=-5.000000)\n"
		"            RelativeScale3D=(X=1.000000,Y=2.000000,Z=1.000000)\n"
		"         End Object\n"
		"         ActorLabel=\"TestWallLabel\"\n"
		"      End Actor\n"
		"      Begin Actor Class=/Script/Engine.PointLight Name=EmptyLight\n"
		"         Begin Object Class=/Script/Engine.PointLightComponent Name=\"LightComponent0\"\n"
		"         End Object\n"
		"      End Actor\n"
		"      Begin Actor Class=/Script/Engine.StaticMeshActor Name=SM_Metal_02\n"
		"         Begin Object Name=\"StaticMeshComponent0\"\n"
		"            StaticMesh=StaticMesh'\"/Game/FutureSlums/Meshes/SM_Metal_6.SM_Metal_6\"'\n"
		"         End Object\n"
		"      End Actor\n"
		"   End Level\n"
		"End Map\n");

	TArray<FTerImportedMeshPiece> Pieces;
	TestTrue(TEXT("T3D parses successfully"), FTerBlueprintLevelPasteTool::ParseLevelClipboardT3D(SampleT3D, Pieces));
	TestEqual(TEXT("Skips actors without StaticMesh and parses two mesh pieces"), Pieces.Num(), 2);
	if (Pieces.Num() != 2)
	{
		return false;
	}

	TestEqual(TEXT("First label"), Pieces[0].Label, FString(TEXT("TestWallLabel")));
	TestEqual(TEXT("First mesh path"), Pieces[0].MeshPath.ToString(), FString(TEXT("/Game/FutureSlums/Meshes/SM_Wall_Basic_01.SM_Wall_Basic_01")));
	TestEqual(TEXT("First override slots"), Pieces[0].OverrideMaterials.Num(), 2);
	TestEqual(TEXT("First override slot 0"), Pieces[0].OverrideMaterials[0].ToString(), FString(TEXT("/Game/FutureSlums/Materials/MI_Wall_01.MI_Wall_01")));
	TestFalse(TEXT("First override slot 1 is empty"), Pieces[0].OverrideMaterials[1].IsValid());
	TestTrue(TEXT("First location"), Pieces[0].WorldTransform.GetLocation().Equals(FVector(-30581.0, -3598.0, 404.0), 0.01));
	TestTrue(TEXT("First rotation"), Pieces[0].WorldTransform.GetRotation().Rotator().Equals(FRotator(0.0, 90.0, -5.0), 0.01));
	TestTrue(TEXT("First scale"), Pieces[0].WorldTransform.GetScale3D().Equals(FVector(1.0, 2.0, 1.0), 0.01));

	TestEqual(TEXT("Second fallback label"), Pieces[1].Label, FString(TEXT("SM_Metal_02")));
	TestEqual(TEXT("Second legacy quoted mesh path"), Pieces[1].MeshPath.ToString(), FString(TEXT("/Game/FutureSlums/Meshes/SM_Metal_6.SM_Metal_6")));
	TestTrue(TEXT("Second default location"), Pieces[1].WorldTransform.GetLocation().Equals(FVector::ZeroVector, 0.01));
	TestTrue(TEXT("Second default scale"), Pieces[1].WorldTransform.GetScale3D().Equals(FVector::OneVector, 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerBlueprintLevelPasteRoundTripTest, "Ter.MapImport.BlueprintLevelPaste.T3DRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerBlueprintLevelPasteRoundTripTest::RunTest(const FString& Parameters)
{
	const TArray<FTerImportedMeshPiece> EmptyPieces;
	TestTrue(TEXT("Empty input yields empty T3D"), FTerBlueprintLevelPasteTool::BuildLevelClipboardT3D(EmptyPieces).IsEmpty());

	TArray<FTerImportedMeshPiece> InputPieces;
	{
		FTerImportedMeshPiece& First = InputPieces.AddDefaulted_GetRef();
		First.Label = TEXT("WallPiece_A");
		First.MeshPath = FSoftObjectPath(TEXT("/Game/FutureSlums/Meshes/SM_Wall_Basic_01.SM_Wall_Basic_01"));
		First.WorldTransform = FTransform(FRotator(10.0, 90.0, -5.0), FVector(1250.5, -420.25, 300.0), FVector(1.0, 2.5, 1.25));
		First.OverrideMaterials.Add(FSoftObjectPath(TEXT("/Game/FutureSlums/Materials/MI_Wall_01.MI_Wall_01")));
		First.OverrideMaterials.Add(FSoftObjectPath());
		First.OverrideMaterials.Add(FSoftObjectPath(TEXT("/Game/FutureSlums/Materials/MI_Trim_02.MI_Trim_02")));
	}
	{
		FTerImportedMeshPiece& Second = InputPieces.AddDefaulted_GetRef();
		Second.Label = TEXT("RoofPiece_B");
		Second.MeshPath = FSoftObjectPath(TEXT("/Game/FutureSlums/Meshes/SM_Metal_6.SM_Metal_6"));
		Second.WorldTransform = FTransform(FRotator(0.0, -45.0, 15.0), FVector(-100.0, 880.0, 620.0), FVector(0.75, 0.75, 1.5));
	}

	const FString GeneratedT3D = FTerBlueprintLevelPasteTool::BuildLevelClipboardT3D(InputPieces);
	TestFalse(TEXT("Generated T3D is not empty"), GeneratedT3D.IsEmpty());

	TArray<FTerImportedMeshPiece> ParsedPieces;
	TestTrue(TEXT("Round-trip T3D parses back"), FTerBlueprintLevelPasteTool::ParseLevelClipboardT3D(GeneratedT3D, ParsedPieces));
	TestEqual(TEXT("Round-trip piece count matches"), ParsedPieces.Num(), InputPieces.Num());
	if (ParsedPieces.Num() != InputPieces.Num())
	{
		return false;
	}

	for (int32 Idx = 0; Idx < InputPieces.Num(); ++Idx)
	{
		const FTerImportedMeshPiece& Expected = InputPieces[Idx];
		const FTerImportedMeshPiece& Actual = ParsedPieces[Idx];

		TestEqual(TEXT("Round-trip label"), Actual.Label, Expected.Label);
		TestEqual(TEXT("Round-trip mesh path"), Actual.MeshPath.ToString(), Expected.MeshPath.ToString());
		TestTrue(TEXT("Round-trip location"), Actual.WorldTransform.GetLocation().Equals(Expected.WorldTransform.GetLocation(), 0.01));
		TestTrue(TEXT("Round-trip rotation"), Actual.WorldTransform.GetRotation().Rotator().Equals(Expected.WorldTransform.GetRotation().Rotator(), 0.01));
		TestTrue(TEXT("Round-trip scale"), Actual.WorldTransform.GetScale3D().Equals(Expected.WorldTransform.GetScale3D(), 0.01));
		TestEqual(TEXT("Round-trip override slot count"), Actual.OverrideMaterials.Num(), Expected.OverrideMaterials.Num());
		for (int32 SlotIdx = 0; SlotIdx < FMath::Min(Actual.OverrideMaterials.Num(), Expected.OverrideMaterials.Num()); ++SlotIdx)
		{
			TestEqual(TEXT("Round-trip override material"), Actual.OverrideMaterials[SlotIdx].ToString(), Expected.OverrideMaterials[SlotIdx].ToString());
		}
	}

	return true;
}

#endif
