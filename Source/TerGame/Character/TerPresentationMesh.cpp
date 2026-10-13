#include "Character/TerPresentationMesh.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"

USkeletalMeshComponent* TerPresentationMesh::Find(const AActor* Owner)
{
	if (!Owner)
	{
		return nullptr;
	}

	static const FName PresentationMeshTag(TEXT("PresentationMesh"));
	if (USkeletalMeshComponent* TaggedMesh = Owner->FindComponentByTag<USkeletalMeshComponent>(PresentationMeshTag))
	{
		return TaggedMesh;
	}

	const ACharacter* Character = Cast<ACharacter>(Owner);
	return Character ? Character->GetMesh() : nullptr;
}

USkeletalMeshComponent* TerPresentationMesh::FindWithSocket(const AActor* Owner, const FName SocketName)
{
	USkeletalMeshComponent* PresentationMesh = Find(Owner);
	if (SocketName.IsNone() || (PresentationMesh && PresentationMesh->DoesSocketExist(SocketName)))
	{
		return PresentationMesh;
	}

	const ACharacter* Character = Cast<ACharacter>(Owner);
	return Character ? Character->GetMesh() : PresentationMesh;
}
