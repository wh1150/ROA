// Copyright Epic Games, Inc. All Rights Reserved.

#include "Map/MapBuilding.h"

#include "Components/DynamicMeshComponent.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "Engine/CollisionProfile.h"
#include "Generators/SweepGenerator.h"

AMapBuilding::AMapBuilding()
{
	DynamicMeshComponent = CreateDefaultSubobject<UDynamicMeshComponent>(TEXT("DynamicMesh"));
	SetRootComponent(DynamicMeshComponent);
	DynamicMeshComponent->SetMobility(EComponentMobility::Static);
	DynamicMeshComponent->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	DynamicMeshComponent->SetGenerateOverlapEvents(false);
}

void AMapBuilding::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RebuildMesh();
}

void AMapBuilding::SetFootprint(const TArray<FVector2D>& InFootprint, const double InHeight)
{
	Footprint = InFootprint;
	Height = InHeight;
	RebuildMesh();
}

#if WITH_EDITOR
void AMapBuilding::PostEditUndo()
{
	Super::PostEditUndo();
	RebuildMesh();
}
#endif

void AMapBuilding::RebuildMesh()
{
	if (Footprint.Num() < 3 || Height <= 0.0)
	{
		DynamicMeshComponent->SetMesh(UE::Geometry::FDynamicMesh3());
		return;
	}

	UE::Geometry::FGeneralizedCylinderGenerator Generator;
	for (const FVector2D Point : Footprint)
	{
		Generator.CrossSection.AppendVertex(FVector2d(Point));
	}
	Generator.Path.Add(FVector3d::Zero());
	Generator.Path.Add(FVector3d(0.0, 0.0, Height));
	Generator.InitialFrame = UE::Geometry::FFrame3d();
	Generator.bCapped = true;
	Generator.Generate();

	DynamicMeshComponent->SetMesh(UE::Geometry::FDynamicMesh3(&Generator));
	DynamicMeshComponent->SetComplexAsSimpleCollisionEnabled(true, true);
}
