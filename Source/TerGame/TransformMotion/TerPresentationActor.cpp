// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/TerPresentationActor.h"

#include "Combat/Component/TerAttackSoundComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Player/Data/TerSmearEffectPreset.h"
#include "TransformMotion/TerWeaponSmearComponent.h"
#include "TransformMotion/TerWeaponScarComponent.h"
#include "VFX/Hit/TerHitVFXComponent.h"
#include "TransformMotion/TerWeaponTrailComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPresentationActor)

ATerPresentationActor::ATerPresentationActor()
{
	PrimaryActorTick.bCanEverTick = false;
	AttackHitVFX = CreateDefaultSubobject<UTerHitVFXComponent>(TEXT("AttackHitVFX"));
	AttackHitVFX->Role = ETerHitVFXRole::Attack;
	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("DefaultSceneRoot"));
	SetRootComponent(SceneRoot);
	SceneRoot->SetMobility(EComponentMobility::Movable);
	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComponent"));
	MeshComponent->SetupAttachment(SceneRoot);
	MeshComponent->SetMobility(EComponentMobility::Movable);
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetGenerateOverlapEvents(false);
	AvoidanceShape = CreateDefaultSubobject<UCapsuleComponent>(TEXT("AvoidanceShape"));
	AvoidanceShape->SetupAttachment(MeshComponent);
	AvoidanceShape->InitCapsuleSize(5.0f, 50.0f);
	AvoidanceShape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AvoidanceShape->SetGenerateOverlapEvents(false);
	AvoidanceShape->SetCanEverAffectNavigation(false);
	AvoidanceShape->SetHiddenInGame(true);
	SmearComponent = CreateDefaultSubobject<UTerWeaponSmearComponent>(TEXT("SmearComponent"));
	AttackSoundComponent = CreateDefaultSubobject<UTerAttackSoundComponent>(TEXT("AttackSoundComponent"));
	ScarComponent = CreateDefaultSubobject<UTerWeaponScarComponent>(TEXT("ScarComponent"));
	TrailComponent = CreateDefaultSubobject<UTerWeaponTrailComponent>(TEXT("TrailComponent"));
	TrailComponent->SetupAttachment(MeshComponent, TEXT("Blade_Tip"));
}

void ATerPresentationActor::BeginPlay()
{
	// The smear component reads the mesh materials in its own BeginPlay.
	SmearComponent->SetTargetMesh(MeshComponent);
	// The avoidance shape is only tested by code; a collision response would let other queries hit the weapon.
	AvoidanceShape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Super::BeginPlay();
}

int32 ATerPresentationActor::StartSmearRequest(UTerSmearEffectPreset* EffectPreset)
{
	if (!EffectPreset || LastSmearRequestId == MAX_int32)
	{
		return INDEX_NONE;
	}

	FTerSmearRequest& Request = SmearRequests.AddDefaulted_GetRef();
	const int32 RequestId = ++LastSmearRequestId;
	Request.Id = RequestId;
	Request.EffectPreset = EffectPreset;
	ApplySmearChange(true, EffectPreset, false);
	return RequestId;
}

void ATerPresentationActor::EndSmearRequest(const int32 RequestId)
{
	const int32 Index = SmearRequests.IndexOfByPredicate([RequestId](const FTerSmearRequest& Request)
	{
		return Request.Id == RequestId;
	});
	if (Index == INDEX_NONE)
	{
		return;
	}

	const bool bWasNewest = Index == SmearRequests.Num() - 1;
	UTerSmearEffectPreset* PreviousPreset = SmearRequests[Index].EffectPreset;
	SmearRequests.RemoveAt(Index);
	if (bWasNewest)
	{
		const bool bActive = !SmearRequests.IsEmpty();
		ApplySmearChange(bActive, bActive ? SmearRequests.Last().EffectPreset.Get() : PreviousPreset, false);
	}
}

void ATerPresentationActor::ResetSmearRequests()
{
	UTerSmearEffectPreset* PreviousPreset = SmearRequests.IsEmpty() ? nullptr : SmearRequests.Last().EffectPreset.Get();
	SmearRequests.Reset();
	ApplySmearChange(false, PreviousPreset, true);
}

void ATerPresentationActor::ApplySmearChange(const bool bActive, UTerSmearEffectPreset* EffectPreset, const bool bImmediate)
{
	if (bActive)
	{
		SmearComponent->StartSmear(EffectPreset);
	}
	else
	{
		SmearComponent->StopSmear(bImmediate);
	}
	ReceiveSmearChanged(bActive, EffectPreset, bImmediate);
}

void ATerPresentationActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	TrailComponent->StopTrails();
	ResetSmearRequests();
	Super::EndPlay(EndPlayReason);
}
