// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Data/PCGBasePointData.h"
#include "Data/PCGSplineData.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Map/PCGTerShantyClusters.h"
#include "Map/PCGTerSpawnShantyHouses.h"
#include "Map/TerPCGTypes.h"
#include "Map/TerShantyHouse.h"
#include "Metadata/PCGMetadata.h"
#include "Metadata/PCGMetadataAttributeTpl.h"
#include "Misc/AutomationTest.h"
#include "PCGComponent.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGPin.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerShantyHouseMigrationTest, "Ter.MapImport.Shanty.BlueprintMigration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerShantyHouseMigrationTest::RunTest(const FString& Parameters)
{
	UClass* HouseClass = LoadClass<ATerShantyHouse>(nullptr,
		TEXT("/Game/Ter/Map/Shanty/Houses/BP_ShantyHouse_00.BP_ShantyHouse_00_C"));
	ATerShantyHouse* Defaults = HouseClass ? HouseClass->GetDefaultObject<ATerShantyHouse>() : nullptr;
	if (!TestTrue(TEXT("Representative house is migrated"), Defaults && Defaults->bUseBlueprintPieces && Defaults->HouseType))
	{
		return false;
	}

	auto Execute = [](const UPCGSettings* Settings, FPCGDataCollection Input, UPCGComponent* Component)
	{
		FPCGTaggedData& SettingsInput = Input.TaggedData.AddDefaulted_GetRef();
		SettingsInput.Data = Settings;
		SettingsInput.Pin = TEXT("Settings");
		const FPCGElementPtr Element = Settings->GetElement();
		TUniquePtr<FPCGContext> Context(Element->Initialize(FPCGInitializeElementParams(&Input, Component, nullptr)));
		Context->InitializeSettings();
		Context->AsyncState.NumAvailableTasks = 1;
		Context->AsyncState.bIsRunningOnMainThread = true;
		Context->AsyncState.EndTime = TNumericLimits<double>::Max();
		return Element->Execute(Context.Get()) ? Context->OutputData : FPCGDataCollection();
	};

	UPCGSplineData* Zone = NewObject<UPCGSplineData>();
	const TArray<FSplinePoint> Corners{
		FSplinePoint(0, FVector(0, 0, 0), ESplinePointType::Linear),
		FSplinePoint(1, FVector(10000, 0, 0), ESplinePointType::Linear),
		FSplinePoint(2, FVector(10000, 10000, 0), ESplinePointType::Linear),
		FSplinePoint(3, FVector(0, 10000, 0), ESplinePointType::Linear)
	};
	Zone->Initialize(Corners, true, FTransform::Identity);
	UDataTable* Table = NewObject<UDataTable>();
	Table->RowStruct = FTerPCGBuildingRow::StaticStruct();
	FTerPCGBuildingRow Row;
	Row.ActorClass = FSoftClassPath(HouseClass);
	Table->AddRow(TEXT("Pilot"), Row);
	UPCGTerShantyClustersSettings* Cluster = NewObject<UPCGTerShantyClustersSettings>();
	Cluster->HouseTable = Table;
	Cluster->AccessMode = 1;
	Cluster->DebugDrawMode = 0;
	FPCGDataCollection ClusterInput;
	ClusterInput.TaggedData.AddDefaulted_GetRef().Data = Zone;
	ClusterInput.TaggedData.Last().Pin = TEXT("Zone");

	FPCGDataCollection OldOutput;
	{
		TGuardValue<bool> Legacy(Defaults->bUseBlueprintPieces, false);
		OldOutput = Execute(Cluster, ClusterInput, nullptr);
	}
	const FPCGDataCollection NewOutput = Execute(Cluster, ClusterInput, nullptr);
	auto FindPoints = [](const FPCGDataCollection& Output, FName Pin)
	{
		const TArray<FPCGTaggedData> Data = Output.GetInputsByPin(Pin);
		return Data.Num() == 1 ? Cast<UPCGBasePointData>(Data[0].Data) : nullptr;
	};
	const UPCGBasePointData* OldHouses = FindPoints(OldOutput, TEXT("Houses"));
	const UPCGBasePointData* NewHouses = FindPoints(NewOutput, TEXT("Houses"));
	if (!TestTrue(TEXT("Both paths generate houses"), OldHouses && NewHouses && OldHouses->GetNumPoints() > 0) ||
		!TestEqual(TEXT("Same-seed house count"), NewHouses->GetNumPoints(), OldHouses->GetNumPoints()))
	{
		return false;
	}
	const UPCGBasePointData* OldAnchors = FindPoints(OldOutput, TEXT("HouseAnchors"));
	const UPCGBasePointData* NewAnchors = FindPoints(NewOutput, TEXT("HouseAnchors"));
	if (!TestTrue(TEXT("Both paths generate anchors"), OldAnchors && NewAnchors) ||
		!TestEqual(TEXT("Same-seed anchor count"), NewAnchors->GetNumPoints(), OldAnchors->GetNumPoints()))
	{
		return false;
	}
	for (int32 Index = 0; Index < OldHouses->GetNumPoints(); ++Index)
	{
		TestTrue(TEXT("Same-seed house transform"), NewHouses->GetTransform(Index).Equals(OldHouses->GetTransform(Index)));
	}
	for (int32 Index = 0; Index < OldAnchors->GetNumPoints(); ++Index)
	{
		TestTrue(TEXT("Same-seed wire anchor"), NewAnchors->GetTransform(Index).Equals(OldAnchors->GetTransform(Index)));
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	AActor* Owner = World->SpawnActor<AActor>();
	UBoxComponent* Root = NewObject<UBoxComponent>(Owner);
	Root->SetMobility(EComponentMobility::Static);
	Root->SetBoxExtent(FVector(10000.0));
	Root->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Owner->SetRootComponent(Root);
	Owner->AddInstanceComponent(Root);
	Root->RegisterComponent();
	UPCGComponent* Component = NewObject<UPCGComponent>(Owner);
	Component->RegisterComponent();
	const UPCGTerSpawnShantyHousesSettings* Spawner = GetDefault<UPCGTerSpawnShantyHousesSettings>();
	FPCGDataCollection SpawnInput;
	SpawnInput.TaggedData.AddDefaulted_GetRef().Data = NewHouses;
	SpawnInput.TaggedData.Last().Pin = PCGPinConstants::DefaultInputLabel;
	const FPCGMetadataAttribute<double>* Depth = NewHouses->Metadata->GetConstTypedAttribute<double>(TEXT("FoundationDepth"));
	const FPCGMetadataAttribute<double>* OldDepth = OldHouses->Metadata->GetConstTypedAttribute<double>(TEXT("FoundationDepth"));
	int32 ExpectedInstances = Defaults->HouseType->Pieces.Num() * NewHouses->GetNumPoints();
	for (int32 Index = 0; Index < NewHouses->GetNumPoints(); ++Index)
	{
		const double Foundation = Depth->GetValueFromItemKey(NewHouses->GetMetadataEntry(Index));
		TestEqual(TEXT("Same-seed foundation depth"), Foundation, OldDepth->GetValueFromItemKey(OldHouses->GetMetadataEntry(Index)));
		ExpectedInstances += Foundation > 0.0 ? 1 : 0;
	}
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		Execute(Spawner, SpawnInput, Component);
		int32 Instances = 0;
		for (const UInstancedStaticMeshComponent* ISM : TInlineComponentArray<UInstancedStaticMeshComponent*>(Owner))
		{
			Instances += ISM->GetInstanceCount();
		}
		TestEqual(TEXT("Instanced pieces after generation"), Instances, ExpectedInstances);
		Component->CleanupLocalImmediate(true);
		TestEqual(TEXT("Cleanup removes generated components"), TInlineComponentArray<UInstancedStaticMeshComponent*>(Owner).Num(), 0);
	}
	World->DestroyWorld(false);
	return true;
}

#endif
