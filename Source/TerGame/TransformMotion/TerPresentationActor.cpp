// Copyright Epic Games, Inc. All Rights Reserved.

#include "TransformMotion/TerPresentationActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Player/Data/TerSmearEffectPreset.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPresentationActor)

ATerPresentationActor::ATerPresentationActor()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("DefaultSceneRoot"));
	SetRootComponent(SceneRoot);
	SceneRoot->SetMobility(EComponentMobility::Movable);
	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComponent"));
	MeshComponent->SetupAttachment(SceneRoot);
	MeshComponent->SetMobility(EComponentMobility::Movable);
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetGenerateOverlapEvents(false);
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
	ReceiveSmearChanged(true, EffectPreset, false);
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
		ReceiveSmearChanged(bActive, bActive ? SmearRequests.Last().EffectPreset.Get() : PreviousPreset, false);
	}
}

void ATerPresentationActor::ResetSmearRequests()
{
	UTerSmearEffectPreset* PreviousPreset = SmearRequests.IsEmpty() ? nullptr : SmearRequests.Last().EffectPreset.Get();
	SmearRequests.Reset();
	TransitionSmearRequestId = INDEX_NONE;
	ReceiveSmearChanged(false, PreviousPreset, true);
}

void ATerPresentationActor::StartTransitionSmear()
{
	EndTransitionSmear();
	TransitionSmearRequestId = StartSmearRequest(TransitionSmearEffectPreset);
}

void ATerPresentationActor::EndTransitionSmear()
{
	const int32 RequestId = TransitionSmearRequestId;
	TransitionSmearRequestId = INDEX_NONE;
	EndSmearRequest(RequestId);
}

void ATerPresentationActor::OnPresentationTransitionFinished(
	ETerTransformTransitionResult, int32, FTransform)
{
	EndTransitionSmear();
}

void ATerPresentationActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetSmearRequests();
	Super::EndPlay(EndPlayReason);
}
