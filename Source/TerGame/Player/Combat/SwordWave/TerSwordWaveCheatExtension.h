#pragma once

#include "GameFramework/CheatManager.h"
#include "TerSwordWaveCheatExtension.generated.h"

/** Development-only setup for the four sword wave module slots. */
UCLASS()
class TERGAME_API UTerSwordWaveCheatExtension : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	UFUNCTION(Exec)
	void TestSwordWave();
};
