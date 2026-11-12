#include "World/Event/TerAreaTransitionPresenter.h"

#include "Components/SceneComponent.h"

ATerAreaTransitionPresenter::ATerAreaTransitionPresenter()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ATerAreaTransitionPresenter::ApplySpatialOffset(const FVector& Offset)
{
	AddActorWorldOffset(Offset, false, nullptr, ETeleportType::TeleportPhysics);
}

void ATerAreaTransitionPresenter::StartCover_Implementation(FGuid RequestId, FGuid PhaseId)
{
}

void ATerAreaTransitionPresenter::StartReveal_Implementation(FGuid RequestId, FGuid PhaseId)
{
}

void ATerAreaTransitionPresenter::Abort_Implementation(FGuid RequestId)
{
}

void ATerAreaTransitionPresenter::ReportPhaseComplete(FGuid RequestId, FGuid PhaseId)
{
	OnPhaseReported.Broadcast(RequestId, PhaseId);
}
