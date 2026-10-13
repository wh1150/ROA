#pragma once

#include "CoreMinimal.h"

class AActor;
class USkeletalMeshComponent;

namespace TerPresentationMesh
{
	/**
	 * Returns the skeletal mesh the player sees: the component tagged "PresentationMesh"
	 * (e.g. a body retargeted from a hidden animation mesh), otherwise the character mesh.
	 */
	TERGAME_API USkeletalMeshComponent* Find(const AActor* Owner);

	/** Like Find, but falls back to the character mesh when the presentation mesh lacks SocketName. */
	TERGAME_API USkeletalMeshComponent* FindWithSocket(const AActor* Owner, FName SocketName);
}
