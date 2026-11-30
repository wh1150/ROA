// Copyright Epic Games, Inc. All Rights Reserved.

#include "Rendering/TerCustomStencil.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "UObject/UObjectIterator.h"

namespace TerCustomStencil
{
	int32 AcquireDynamicStencil(const UWorld* World, bool bPreferHigh, const TSet<int32>* ExtraUsed)
	{
		bool Used[256] = {};

		if (World != nullptr)
		{
			for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
			{
				if (It->GetWorld() == World && It->bRenderCustomDepth)
				{
					Used[FMath::Clamp(It->CustomDepthStencilValue, 0, 255)] = true;
				}
			}
		}

		if (ExtraUsed != nullptr)
		{
			for (int32 Value : *ExtraUsed)
			{
				if (Value >= 0 && Value <= 255)
				{
					Used[Value] = true;
				}
			}
		}

		if (bPreferHigh)
		{
			for (int32 Stencil = DynamicPoolMax; Stencil >= DynamicPoolMin; --Stencil)
			{
				if (!Used[Stencil])
				{
					return Stencil;
				}
			}
		}
		else
		{
			for (int32 Stencil = DynamicPoolMin; Stencil <= DynamicPoolMax; ++Stencil)
			{
				if (!Used[Stencil])
				{
					return Stencil;
				}
			}
		}

		return None;
	}
}
