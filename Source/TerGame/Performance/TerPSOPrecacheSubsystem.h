// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Subsystems/GameInstanceSubsystem.h"

#include "TerPSOPrecacheSubsystem.generated.h"

/** Stores completion of the one-time process-wide runtime PSO precache gate. */
UCLASS()
class TERGAME_API UTerPSOPrecacheSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	bool IsInitialRuntimePSOPrecacheComplete() const { return bInitialRuntimePSOPrecacheComplete; }
	void MarkInitialRuntimePSOPrecacheComplete() { bInitialRuntimePSOPrecacheComplete = true; }

private:
	bool bInitialRuntimePSOPrecacheComplete = false;
};
