// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Logging/LogMacros.h"

class UObject;

TERGAME_API DECLARE_LOG_CATEGORY_EXTERN(LogTer, Log, All);
TERGAME_API DECLARE_LOG_CATEGORY_EXTERN(LogTerExperience, Log, All);
TERGAME_API DECLARE_LOG_CATEGORY_EXTERN(LogTerAbilitySystem, Log, All);
TERGAME_API DECLARE_LOG_CATEGORY_EXTERN(LogTerTeams, Log, All);
TERGAME_API DECLARE_LOG_CATEGORY_EXTERN(LogTerDialogue, Log, All);

TERGAME_API FString GetClientServerContextString(UObject* ContextObject = nullptr);
