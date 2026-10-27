#pragma once

#include "GameFramework/CheatManager.h"
#include "TerCooperativeAttackCheatExtension.generated.h"

/** Development-only setup for the four cooperative attack module slots. */
UCLASS()
class TERGAME_API UTerCooperativeAttackCheatExtension : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	UFUNCTION(Exec)
	void TestCoopAttack();
};
