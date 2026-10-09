// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/TerWeaponSmearComponent.h"

#include "Components/MeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Data/TerSmearEffectPreset.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerWeaponSmearComponent)

// Parameter names exposed by the Dynamic Smears MF_Smear material function.
namespace TerWeaponSmearParameters
{
	const FName VectorToPrevious(TEXT("VectorToPrevious"));
	const FName Enabled(TEXT("Enabled"));
	const FName IsSkinnedMesh(TEXT("IsSkinnedMesh"));
	const FName Density(TEXT("Density"));
	const FName PullAngle(TEXT("Pull angle"));
	const FName SpikeVariation(TEXT("Spike variation"));
	const FName Midpoint(TEXT("Midpoint"));
	const FName MaxDistanceFromBone(TEXT("MaxDistanceFromBone"));
}

UTerWeaponSmearComponent::UTerWeaponSmearComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// Read the owner location after animation and attachment updates for this frame.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UTerWeaponSmearComponent::SetTargetMesh(UMeshComponent* InTargetMesh)
{
	TargetMesh = InTargetMesh;
}

void UTerWeaponSmearComponent::BeginPlay()
{
	Super::BeginPlay();
	RefreshMaterials();
}

void UTerWeaponSmearComponent::RefreshMaterials()
{
	MaterialInstances.Reset();
	if (!TargetMesh)
	{
		return;
	}

	for (int32 Index = 0; Index < TargetMesh->GetNumMaterials(); ++Index)
	{
		UMaterialInstanceDynamic* Instance = Cast<UMaterialInstanceDynamic>(TargetMesh->GetMaterial(Index));
		if (!Instance && TargetMesh->GetMaterial(Index))
		{
			Instance = TargetMesh->CreateAndSetMaterialInstanceDynamic(Index);
		}
		if (Instance)
		{
			MaterialInstances.Add(Instance);
		}
	}

	SetScalarParameter(TerWeaponSmearParameters::IsSkinnedMesh, 0.0f);
	SetScalarParameter(TerWeaponSmearParameters::Enabled, bSmearActive ? 1.0f : 0.0f);
	SetSmearVector(FVector::ZeroVector);
}

void UTerWeaponSmearComponent::StartSmear(UTerSmearEffectPreset* EffectPreset)
{
	const AActor* Owner = GetOwner();
	if (!EffectPreset || !Owner)
	{
		return;
	}

	SetScalarParameter(TerWeaponSmearParameters::Density, EffectPreset->Density);
	SetScalarParameter(TerWeaponSmearParameters::PullAngle, EffectPreset->PullAngle);
	SetScalarParameter(TerWeaponSmearParameters::SpikeVariation, EffectPreset->SpikeVariation);
	SetScalarParameter(TerWeaponSmearParameters::Midpoint, EffectPreset->Midpoint);
	SetScalarParameter(TerWeaponSmearParameters::MaxDistanceFromBone, EffectPreset->MaxDistanceFromBone);
	CatchUpSpeed = EffectPreset->CatchupSpeed;
	FadeOutDuration = EffectPreset->FadeOutDuration;

	if (!bSmearActive && !IsComponentTickEnabled())
	{
		// Starting fresh: the trail begins at the current location instead of a stale one.
		SmearEndLocation = Owner->GetActorLocation();
	}
	bSmearActive = true;
	SetScalarParameter(TerWeaponSmearParameters::Enabled, 1.0f);
	SetComponentTickEnabled(true);
}

void UTerWeaponSmearComponent::StopSmear(const bool bImmediate)
{
	const AActor* Owner = GetOwner();
	if (bImmediate || !Owner || FadeOutDuration <= 0.0f)
	{
		FinishSmear();
		return;
	}
	if (!bSmearActive)
	{
		return;
	}

	bSmearActive = false;
	DistanceOnFadeStart = FVector::Dist(SmearEndLocation, Owner->GetActorLocation());
	TimeSinceFadeStarted = 0.0f;
}

void UTerWeaponSmearComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		FinishSmear();
		return;
	}

	const FVector OwnerLocation = Owner->GetActorLocation();
	SetSmearVector(SmearEndLocation - OwnerLocation);

	if (bSmearActive)
	{
		SmearEndLocation = FMath::VInterpTo(SmearEndLocation, OwnerLocation, DeltaTime, CatchUpSpeed);
		return;
	}

	// Fading: shrink the trail toward the owner, then disable the material.
	TimeSinceFadeStarted += DeltaTime;
	const float FadeAlpha = FMath::Clamp(TimeSinceFadeStarted / FadeOutDuration, 0.0f, 1.0f);
	if (FadeAlpha >= 1.0f)
	{
		FinishSmear();
		return;
	}
	const FVector Trail = SmearEndLocation - OwnerLocation;
	SmearEndLocation = OwnerLocation + Trail.GetSafeNormal() * ((1.0f - FadeAlpha) * DistanceOnFadeStart);
}

void UTerWeaponSmearComponent::SetScalarParameter(const FName ParameterName, const float Value) const
{
	for (UMaterialInstanceDynamic* Instance : MaterialInstances)
	{
		if (Instance)
		{
			Instance->SetScalarParameterValue(ParameterName, Value);
		}
	}
}

void UTerWeaponSmearComponent::SetSmearVector(const FVector& Vector) const
{
	for (UMaterialInstanceDynamic* Instance : MaterialInstances)
	{
		if (Instance)
		{
			Instance->SetVectorParameterValue(TerWeaponSmearParameters::VectorToPrevious, FLinearColor(Vector));
		}
	}
}

void UTerWeaponSmearComponent::FinishSmear()
{
	bSmearActive = false;
	SetScalarParameter(TerWeaponSmearParameters::Enabled, 0.0f);
	SetSmearVector(FVector::ZeroVector);
	SetComponentTickEnabled(false);
}
