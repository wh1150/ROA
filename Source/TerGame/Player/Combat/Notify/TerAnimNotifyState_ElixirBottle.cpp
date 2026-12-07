#include "TerAnimNotifyState_ElixirBottle.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"

USkeletalMeshComponent* UTerAnimNotifyState_ElixirBottle::ResolveBody(USkeletalMeshComponent* MeshComp) const
{
	if (MeshComp && MeshComp->GetOwner())
	{
		static const FName BodyName(TEXT("SchoolGirlBody"));
		TInlineComponentArray<USkeletalMeshComponent*> Meshes(MeshComp->GetOwner());
		for (USkeletalMeshComponent* Mesh : Meshes)
		{
			if (Mesh->GetFName() == BodyName && Mesh->DoesSocketExist(SocketName))
			{
				return Mesh;
			}
		}
	}
	return MeshComp;
}

void UTerAnimNotifyState_ElixirBottle::NotifyBegin(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(ResolveBody(MeshComp), Animation, TotalDuration, EventReference);
}

void UTerAnimNotifyState_ElixirBottle::NotifyEnd(USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(ResolveBody(MeshComp), Animation, EventReference);
}
