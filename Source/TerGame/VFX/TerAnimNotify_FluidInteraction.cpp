#include "VFX/TerAnimNotify_FluidInteraction.h"
#include "VFX/TerFluidInteractionComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

void UTerAnimNotify_FluidInteraction::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& Reference)
{
	Super::Notify(MeshComp, Animation, Reference);
	if (!MeshComp || !MeshComp->GetOwner() || !MeshComp->GetWorld() || !MeshComp->GetWorld()->IsGameWorld()) { return; }
	if (!SocketName.IsNone() && !MeshComp->DoesSocketExist(SocketName)) { return; }
	if (auto* Component = MeshComp->GetOwner()->FindComponentByClass<UTerFluidInteractionComponent>())
	{
		Component->TriggerInteraction(SocketName.IsNone() ? MeshComp->GetOwner()->GetActorTransform() : MeshComp->GetSocketTransform(SocketName), Profile);
	}
}
