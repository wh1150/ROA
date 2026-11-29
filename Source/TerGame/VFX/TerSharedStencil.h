#pragma once

#include "CoreMinimal.h"

class UPrimitiveComponent;
class UWorld;

namespace TerSharedStencil
{
	TERGAME_API TBitArray<> CollectOccupied(const UWorld* World);
	TERGAME_API int32 Acquire(UPrimitiveComponent* Component, TBitArray<>* Occupied = nullptr);
	TERGAME_API void Release(TWeakObjectPtr<UPrimitiveComponent> Component);
}
