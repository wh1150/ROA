// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Subsystems/EngineSubsystem.h"
#include "TerExperienceManager.generated.h"

/**
 * Runtime arbitration for Ter Experience Game Feature plugin activation.
 * Editor-specific PIE reset wiring lives in the TerEditor module.
 */
UCLASS()
class TERGAME_API UTerExperienceManager : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	/** Clears stale activation requests before a new PIE session begins. */
	void OnPlayInEditorBegun();

	/** Records one world requesting a Game Feature plugin activation. */
	static void NotifyOfPluginActivation(const FString& PluginURL);

	/** Returns true only for the final requester that may deactivate the plugin. */
	static bool RequestToDeactivatePlugin(const FString& PluginURL);

private:
	TMap<FString, int32> GameFeaturePluginRequestCountMap;
};