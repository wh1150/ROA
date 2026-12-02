// Copyright Epic Games, Inc. All Rights Reserved.

#include "Rendering/TerMeshBlendVolume.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Rendering/TerMeshBlendWorldSubsystem.h"

#if WITH_EDITOR
ATerMeshBlendVolume::FOnVolumeEditorAction ATerMeshBlendVolume::OnBakeVolumeRequested;
ATerMeshBlendVolume::FOnVolumeEditorAction ATerMeshBlendVolume::OnClearVolumeRequested;
#endif

ATerMeshBlendVolume::ATerMeshBlendVolume()
{
	PrimaryActorTick.bCanEverTick = false;

	BoundsBox = CreateDefaultSubobject<UBoxComponent>(TEXT("BoundsBox"));
	BoundsBox->SetBoxExtent(FVector(500.0, 500.0, 300.0), false);
	BoundsBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BoundsBox->SetGenerateOverlapEvents(false);
	BoundsBox->SetCanEverAffectNavigation(false);
	BoundsBox->bDrawOnlyIfSelected = false;
	BoundsBox->ShapeColor = FColor(64, 200, 255, 255);
	BoundsBox->SetLineThickness(2.0f);
	RootComponent = BoundsBox;
}

FBox ATerMeshBlendVolume::GetWorldBounds() const
{
	if (!BoundsBox)
	{
		return FBox(ForceInit);
	}
	const FVector Extent = BoundsBox->GetUnscaledBoxExtent();
	return FBox(-Extent, Extent).TransformBy(BoundsBox->GetComponentTransform());
}

bool ATerMeshBlendVolume::ContainsPoint(const FVector& WorldPoint) const
{
	if (!BoundsBox)
	{
		return false;
	}
	const FVector Local = BoundsBox->GetComponentTransform().InverseTransformPosition(WorldPoint);
	const FVector Extent = BoundsBox->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X
		&& FMath::Abs(Local.Y) <= Extent.Y
		&& FMath::Abs(Local.Z) <= Extent.Z;
}

bool ATerMeshBlendVolume::IntersectsBox(const FBox& WorldBox) const
{
	if (!BoundsBox || !WorldBox.IsValid)
	{
		return false;
	}
	if (!GetWorldBounds().Intersect(WorldBox))
	{
		return false;
	}
	const FBox LocalBox = WorldBox.TransformBy(BoundsBox->GetComponentTransform().Inverse());
	const FVector Extent = BoundsBox->GetUnscaledBoxExtent();
	return LocalBox.Intersect(FBox(-Extent, Extent));
}

void ATerMeshBlendVolume::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	RegisterWithSubsystem();
}

void ATerMeshBlendVolume::BeginPlay()
{
	Super::BeginPlay();
	RegisterWithSubsystem();
}

void ATerMeshBlendVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterFromSubsystem();
	Super::EndPlay(EndPlayReason);
}

void ATerMeshBlendVolume::Destroyed()
{
	UnregisterFromSubsystem();
	Super::Destroyed();
}

void ATerMeshBlendVolume::RegisterWithSubsystem()
{
	if (UWorld* World = GetWorld(); World && !HasAnyFlags(RF_ClassDefaultObject))
	{
		if (UTerMeshBlendWorldSubsystem* Subsystem = World->GetSubsystem<UTerMeshBlendWorldSubsystem>())
		{
			Subsystem->RegisterVolume(this);
		}
	}
}

void ATerMeshBlendVolume::UnregisterFromSubsystem()
{
	if (UWorld* World = GetWorld())
	{
		if (UTerMeshBlendWorldSubsystem* Subsystem = World->GetSubsystem<UTerMeshBlendWorldSubsystem>())
		{
			Subsystem->UnregisterVolume(this);
		}
	}
}

#if WITH_EDITOR
void ATerMeshBlendVolume::BakeVolume()
{
	OnBakeVolumeRequested.ExecuteIfBound(this);
}

void ATerMeshBlendVolume::ClearVolume()
{
	OnClearVolumeRequested.ExecuteIfBound(this);
}
#endif
