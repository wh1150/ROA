// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"

class UStaticMeshComponent;

/**
 * Collision for cutouts with Cut Collision on. A component's collision comes from its mesh asset and cannot be cut in
 * place, so a cut mesh gets a collision proxy instead: a hidden static mesh component attached to it (saved on its
 * actor, so it streams with it) whose mesh is the cut mesh's LOD0 minus every collision cutter in its custom primitive
 * data, used as complex-as-simple collision. The cut mesh's own collision is turned off while the proxy exists.
 *
 * The collision meshes are generated in the editor (VariantFolder/Collision, named after a hash of the source mesh, its
 * transform and the cutters) and shared by identical cuts. Instanced meshes are not supported: their instances share one
 * body setup.
 */
namespace TerCutoutCollision
{
	/** Component tag of collision proxies: never cut, never filled. */
	TERGAME_API extern const FName ProxyTag;

#if WITH_EDITOR
	/**
	 * Brings Target's collision in line with the collision cutters in its custom primitive data: builds or reuses the
	 * collision mesh, creates, updates or removes the proxy, and turns Target's own collision off or back on.
	 * Call after its slots changed, inside Target->Modify().
	 */
	TERGAME_API void Update(UStaticMeshComponent* Target);

	/** True when Update would change nothing (no mesh to build, no proxy or collision setting to change). */
	TERGAME_API bool IsUpToDate(const UStaticMeshComponent* Target);
#endif
}
