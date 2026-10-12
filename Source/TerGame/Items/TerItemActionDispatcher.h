#pragma once

#include "CoreMinimal.h"

class APlayerController;
class ATerPlayerState;
class UTerItemInstance;

namespace TerItemActionDispatcher
{
	/** Sends the shared item-use Gameplay Event payload. Returns the number of triggered abilities. */
	TERGAME_API int32 SendUseEvent(ATerPlayerState* PlayerState, APlayerController* Instigator, UTerItemInstance* ItemInstance);
}
