// Copyright Epic Games, Inc. All Rights Reserved.

#include "Suget/Prototype/TerPrototypeTreasure.h"

#include "Suget/Scan/TerScannableComponent.h"
#include "Suget/TerCompanionInterestComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ATerPrototypeTreasure::ATerPrototypeTreasure()
{
	PrimaryActorTick.bCanEverTick = false;

	CubeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cube"));
	CubeMesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	CubeMesh->SetCollisionObjectType(ECC_WorldDynamic);
	CubeMesh->SetGenerateOverlapEvents(true);
	CubeMesh->SetRelativeScale3D(FVector(1.2f, 1.0f, 0.75f));
	SetRootComponent(CubeMesh);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeAsset.Succeeded())
	{
		CubeMesh->SetStaticMesh(CubeAsset.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BasicMaterial.Succeeded())
	{
		CubeMesh->SetMaterial(0, BasicMaterial.Object);
	}

	InterestPoint = CreateDefaultSubobject<UTerCompanionInterestComponent>(TEXT("InterestPoint"));
	InterestPoint->SetupAttachment(CubeMesh);
	InterestPoint->SetRelativeLocation(FVector(0.0f, 0.0f, 100.0f));

	ScannableComponent = CreateDefaultSubobject<UTerScannableComponent>(TEXT("Scannable"));
	ScannableComponent->SetMaxScanDistance(5000.0f);
	ScannableComponent->SetScannableInfo(
		NSLOCTEXT("TerScan", "PrototypeTreasureName", "보물상자"),
		NSLOCTEXT("TerScan", "PrototypeTreasureDescription", "스캔 가능한 테스트용 보물상자"));
}

void ATerPrototypeTreasure::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	CubeMesh->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(PrototypeColor));
}
