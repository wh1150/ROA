#pragma once

#include "Components/ExponentialHeightFogComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/PostProcessVolume.h"
#include "GameFramework/Volume.h"

namespace TerTransitionActorFilter
{
	inline bool IsExcluded(const AActor* Actor)
	{
		static const FName KeepTag(TEXT("TerTransitionKeep"));
		if (!IsValid(Actor) || Actor->ActorHasTag(KeepTag)
			|| Actor->IsA<AVolume>() || Actor->IsA<APostProcessVolume>())
		{
			return true;
		}

		TInlineComponentArray<UActorComponent*> Components(Actor);
		for (const UActorComponent* Component : Components)
		{
			if (Component->IsA<UDirectionalLightComponent>() || Component->IsA<USkyLightComponent>()
				|| Component->IsA<USkyAtmosphereComponent>() || Component->IsA<UExponentialHeightFogComponent>()
				|| Component->IsA<ULocalFogVolumeComponent>() || Component->IsA<UVolumetricCloudComponent>()
				|| Component->IsA<UPostProcessComponent>())
			{
				return true;
			}
		}
		return false;
	}
}
