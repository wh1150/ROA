#include "VFX/TerAnimNotifyState_FluidTrail.h"
#include "VFX/TerFluidInteractionComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "VFX/TerFluidTrailPath.h"
#include "Animation/AnimInstance.h"
#include "Engine/World.h"

void UTerAnimNotifyState_FluidTrail::NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, float Duration, const FAnimNotifyEventReference& Reference)
{
	Super::NotifyBegin(Mesh, Animation, Duration, Reference);
	if (auto* Endpoint = TrailEndpoint(Mesh))
	{
		if (AuthoredPath) { Endpoint->BeginAuthoredTrail(this, Mesh, AuthoredPath); }
		else { Endpoint->BeginTrail(this, Mesh, SocketName); }
	}
}

void UTerAnimNotifyState_FluidTrail::NotifyTick(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, float DeltaTime, const FAnimNotifyEventReference& Reference)
{
	Super::NotifyTick(Mesh, Animation, DeltaTime, Reference);
	if (auto* Endpoint = TrailEndpoint(Mesh))
	{
		if (AuthoredPath)
		{
			if (auto* Anim = Mesh->GetAnimInstance()) { Endpoint->UpdateAuthoredTrail(this, AuthoredPath, Anim->Montage_GetPosition(AuthoredPath->Montage) - AuthoredPath->StartTime, DeltaTime); }
		}
		else { Endpoint->UpdateTrail(this, Mesh, SocketName, Profile, DeltaTime); }
	}
}

void UTerAnimNotifyState_FluidTrail::NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& Reference)
{
	if (auto* Endpoint = TrailEndpoint(Mesh))
	{
		// Flush the final authored point on normal completion, but not on cancellation.
		if (AuthoredPath && Mesh->GetAnimInstance() && Mesh->GetAnimInstance()->Montage_GetPosition(AuthoredPath->Montage) >= AuthoredPath->EndTime - .001f)
		{
			Endpoint->UpdateAuthoredTrail(this, AuthoredPath, AuthoredPath->EndTime - AuthoredPath->StartTime, FMath::Max(Mesh->GetWorld()->GetDeltaSeconds(), .001f));
		}
		Endpoint->EndTrail(this);
	}
	Super::NotifyEnd(Mesh, Animation, Reference);
}

UTerFluidInteractionComponent* UTerAnimNotifyState_FluidTrail::TrailEndpoint(USkeletalMeshComponent* Mesh)
{
	return Mesh && Mesh->GetOwner() && Mesh->GetWorld() && Mesh->GetWorld()->IsGameWorld()
		? Mesh->GetOwner()->FindComponentByClass<UTerFluidInteractionComponent>() : nullptr;
}
