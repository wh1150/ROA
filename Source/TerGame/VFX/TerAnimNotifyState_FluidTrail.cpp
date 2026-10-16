#include "VFX/TerAnimNotifyState_FluidTrail.h"
#include "VFX/TerFluidInteractionComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

void UTerAnimNotifyState_FluidTrail::NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, float Duration, const FAnimNotifyEventReference& Reference)
{
	Super::NotifyBegin(Mesh, Animation, Duration, Reference);
	if (auto* Endpoint = TrailEndpoint(Mesh)) { Endpoint->BeginTrail(this, Mesh, SocketName); }
}

void UTerAnimNotifyState_FluidTrail::NotifyTick(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, float DeltaTime, const FAnimNotifyEventReference& Reference)
{
	Super::NotifyTick(Mesh, Animation, DeltaTime, Reference);
	if (auto* Endpoint = TrailEndpoint(Mesh)) { Endpoint->UpdateTrail(this, Mesh, SocketName, Profile, DeltaTime); }
}

void UTerAnimNotifyState_FluidTrail::NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& Reference)
{
	if (auto* Endpoint = TrailEndpoint(Mesh)) { Endpoint->EndTrail(this); }
	Super::NotifyEnd(Mesh, Animation, Reference);
}

UTerFluidInteractionComponent* UTerAnimNotifyState_FluidTrail::TrailEndpoint(USkeletalMeshComponent* Mesh)
{
	return Mesh && Mesh->GetOwner() && Mesh->GetWorld() && Mesh->GetWorld()->IsGameWorld()
		? Mesh->GetOwner()->FindComponentByClass<UTerFluidInteractionComponent>() : nullptr;
}
