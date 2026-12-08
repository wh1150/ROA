#include "Common/TerWalkerOptimization.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarWalkerOptimization(TEXT("ter.Walker.Optimization"), 1,
		TEXT("Walker performance changes for before/after measurement. 1 = enabled, 0 = previous behavior.\n")
		TEXT("Weapon collision is read at BeginPlay: restart the level after changing it."));
}

bool TerWalkerOptimization::IsEnabled()
{
	return CVarWalkerOptimization.GetValueOnGameThread() != 0;
}
