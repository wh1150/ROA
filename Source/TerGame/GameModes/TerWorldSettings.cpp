// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/TerWorldSettings.h"

#include "Engine/AssetManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerWorldSettings)

FPrimaryAssetId ATerWorldSettings::GetDefaultGameplayExperience() const
{
	if (DefaultGameplayExperience.IsNull())
	{
		return FPrimaryAssetId();
	}

	const FPrimaryAssetId ExperienceId = UAssetManager::Get().GetPrimaryAssetIdForPath(DefaultGameplayExperience.ToSoftObjectPath());
	if (!ExperienceId.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("%s.DefaultGameplayExperience could not resolve to a Primary Asset ID: %s"),
			*GetPathNameSafe(this), *DefaultGameplayExperience.ToString());
	}

	return ExperienceId;
}
