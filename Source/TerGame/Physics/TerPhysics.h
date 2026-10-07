#pragma once

#include "Engine/EngineTypes.h"

namespace TerTraceChannel
{
	inline constexpr ECollisionChannel Traversable = ECC_GameTraceChannel1;
	inline constexpr ECollisionChannel Mouse = ECC_GameTraceChannel2;
	inline constexpr ECollisionChannel Combat = ECC_GameTraceChannel4;
}

namespace TerObjectType
{
	inline constexpr ECollisionChannel Obstacle = ECC_GameTraceChannel3;
	inline constexpr ECollisionChannel Player = ECC_GameTraceChannel5;
	inline constexpr ECollisionChannel Enemy = ECC_GameTraceChannel6;
	inline constexpr ECollisionChannel Attack = ECC_GameTraceChannel7;
}
