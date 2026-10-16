// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Subsystems/GameInstanceSubsystem.h"

#include "TerPSOPrecacheSubsystem.generated.h"

/** Records initial PSO preparation in this GameInstance; each Experience still waits for its own work. */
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
