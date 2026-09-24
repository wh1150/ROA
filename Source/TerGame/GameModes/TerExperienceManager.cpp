// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/TerExperienceManager.h"

#include "Engine/Engine.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerExperienceManager)

void UTerExperienceManager::OnPlayInEditorBegun()
{
	ensure(GameFeaturePluginRequestCountMap.IsEmpty());
	GameFeaturePluginRequestCountMap.Empty();
}

void UTerExperienceManager::NotifyOfPluginActivation(const FString& PluginURL)
{
	if (!GEngine || PluginURL.IsEmpty())
	{
		return;
	}

	if (UTerExperienceManager* ExperienceManagerSubsystem = GEngine->GetEngineSubsystem<UTerExperienceManager>())
	{
		int32& Count = ExperienceManagerSubsystem->GameFeaturePluginRequestCountMap.FindOrAdd(PluginURL);
		++Count;
	}
}

bool UTerExperienceManager::RequestToDeactivatePlugin(const FString& PluginURL)
{
	if (!GEngine || PluginURL.IsEmpty())
	{
		return true;
	}

	if (UTerExperienceManager* ExperienceManagerSubsystem = GEngine->GetEngineSubsystem<UTerExperienceManager>())
	{
		int32* Count = ExperienceManagerSubsystem->GameFeaturePluginRequestCountMap.Find(PluginURL);
		if (!Count || *Count <= 1)
		{
			ExperienceManagerSubsystem->GameFeaturePluginRequestCountMap.Remove(PluginURL);
			return true;
		}

		--(*Count);
		return false;
	}

	return true;
}